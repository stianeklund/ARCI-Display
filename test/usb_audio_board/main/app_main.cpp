// The board as a USB sound card, on its own. It sends a 1234 Hz tone to the PC, expects 1367 Hz from it and reports
// every 10 s whether sound was lost or repeated. The codec is only the clock: the amplifier stays off.
#include <algorithm>
#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>

#include "board_audio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tone_check.h"
#include "tone_source.h"
#include "usb_audio.h"

namespace {

constexpr const char *TAG = "USB_TEST_APP";

constexpr uint32_t kToPcHertz = 1234;
constexpr uint32_t kFromPcHertz = 1367;
constexpr TickType_t kReportPeriod = pdMS_TO_TICKS(10'000);

constexpr uint32_t kAudioStackBytes = 6144;
constexpr UBaseType_t kAudioPriority = 16;
constexpr BaseType_t kAudioCore = 0;

// The touch controller's bus, as in main/gfx/touch_init.cpp
constexpr gpio_num_t kSdaPin = GPIO_NUM_7;
constexpr gpio_num_t kSclPin = GPIO_NUM_8;

constexpr uint32_t kCodecWaitMs = 100;
constexpr uint32_t kStartBlocks = 100'000 / board_audio::kBlockUs;  // Not counted by the codec

class AudioTest {
public:
    AudioTest(board_audio::Codec &codec, usb_audio::UsbAudio &usb) : codec_(codec), usb_(usb) {}

    void start() {
        task_ = xTaskCreateStaticPinnedToCore(task_entry, "audio", kAudioStackBytes, this, kAudioPriority, stack_,
                                              &task_memory_, kAudioCore);
    }

    TaskHandle_t task() const { return task_; }
    uint32_t glitches() const { return glitches_; }
    uint32_t dropouts() const { return dropouts_; }
    // Peak since the last call
    uint32_t take_level() { return level_.exchange(0); }

private:
    static void task_entry(void *test) { static_cast<AudioTest *>(test)->run(); }

    void run() {
        const board_audio::Block speaker{};  // Silence
        board_audio::Block microphone;
        uint32_t written = 0;
        codec_.start();
        while (true) {
            const uint32_t blocks = codec_.wait(kCodecWaitMs);
            for (uint32_t i = 0; i < blocks; ++i) {
                if (codec_.write(speaker) != ESP_OK) {
                    break;
                }
                if (written < kStartBlocks && ++written == kStartBlocks) {
                    codec_.clear_counters();
                }
                receive();
                send();
            }
            while (codec_.read(microphone)) {
            }
        }
    }

    void receive() {
        board_audio::Block block;
        const bool sound = usb_.from_pc(block);
        if (!usb_.out_open()) {
            return;  // The counts of the last stream stay until the next one
        }
        if (usb_.out_streams() != checked_stream_) {
            checked_stream_ = usb_.out_streams();
            check_.reset();
        }
        uint32_t peak = 0;
        for (const int16_t sample : block) {
            check_.add(sample);
            peak = std::max(peak, static_cast<uint32_t>(std::min(std::abs(static_cast<int>(sample)), 32767)));
        }
        if (sound && peak > level_.load()) {
            level_ = peak;
        }
        glitches_ = check_.glitches();
        dropouts_ = check_.dropouts();
    }

    void send() {
        board_audio::Block block;
        for (int16_t &sample : block) {
            sample = source_.next();
        }
        usb_.to_pc(block);
    }

    board_audio::Codec &codec_;
    usb_audio::UsbAudio &usb_;
    ToneSource source_{kToPcHertz};
    ToneCheck check_{kFromPcHertz};
    uint32_t checked_stream_ = 0;
    std::atomic<uint32_t> glitches_{0};
    std::atomic<uint32_t> dropouts_{0};
    std::atomic<uint32_t> level_{0};
    TaskHandle_t task_ = nullptr;
    StaticTask_t task_memory_{};
    StackType_t stack_[kAudioStackBytes]{};
};

// Load of one core, percent x10, since the last call
class CpuLoad {
public:
    explicit CpuLoad(BaseType_t core) : core_(core) {}

    uint32_t take() {
        const uint32_t idle = ulTaskGetIdleRunTimeCounterForCore(core_);  // Microseconds
        const int64_t now = esp_timer_get_time();
        const uint32_t idle_passed = idle - idle_;
        const auto passed = static_cast<uint32_t>(now - time_);
        idle_ = idle;
        time_ = now;
        return passed == 0 ? 0 : 1000 - std::min<uint32_t>(1000, uint64_t{idle_passed} * 1000 / passed);
    }

private:
    BaseType_t core_;
    uint32_t idle_ = 0;
    int64_t time_ = 0;
};

esp_err_t open_codec(board_audio::Codec &codec) {
    i2c_master_bus_config_t bus_config = {};
    bus_config.i2c_port = I2C_NUM_0;
    bus_config.sda_io_num = kSdaPin;
    bus_config.scl_io_num = kSclPin;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;
    bus_config.flags.enable_internal_pullup = true;
    i2c_master_bus_handle_t bus = nullptr;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &bus), TAG, "I2C bus");
    return codec.open(bus, 0);
}

void report(AudioTest &test, usb_audio::UsbAudio &usb, const board_audio::Codec &codec, CpuLoad &cpu0,
            CpuLoad &cpu1) {
    const usb_audio::Stats s = usb.stats();
    printf("USB_TEST: t=%" PRIu32 " mounted=%d speed=%s out_on=%d in_on=%d",
           static_cast<uint32_t>(esp_timer_get_time() / 1'000'000), s.mounted, s.high_speed ? "hs" : "fs", s.out_open,
           s.in_open);
    printf(" out_glitch=%" PRIu32 " out_drop=%" PRIu32 " out_under=%" PRIu32 " out_over=%" PRIu32
           " out_level=%" PRIu32 " out_fill_min=%" PRIu32 " out_fill_max=%" PRIu32,
           test.glitches(), test.dropouts(), s.out_under, s.out_over, test.take_level(), s.out_fill_min,
           s.out_fill_max);
    printf(" in_over=%" PRIu32 " in_fill_min=%" PRIu32 " in_fill_max=%" PRIu32 " fb=%" PRIu32, s.in_over,
           s.in_fill_min, s.in_fill_max, s.feedback);
    printf(" spk_under=%" PRIu32 " mic_over=%" PRIu32 " cpu0=%" PRIu32 " cpu1=%" PRIu32, codec.speaker_underruns(),
           codec.mic_overruns(), cpu0.take(), cpu1.take());
    printf(" ram=%u ram_min=%u ram_block=%u stack_usb=%" PRIu32 " stack_audio=%u\n",
           static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
           static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)), s.stack_free,
           static_cast<unsigned>(uxTaskGetStackHighWaterMark(test.task())));
}

}  // namespace

extern "C" void app_main() {
    static board_audio::Codec codec;
    static usb_audio::UsbAudio usb;
    static AudioTest test(codec, usb);
    ESP_ERROR_CHECK(open_codec(codec));
    ESP_ERROR_CHECK(usb.start());
    test.start();

    CpuLoad cpu0(0);
    CpuLoad cpu1(1);
    cpu0.take();
    cpu1.take();
    TickType_t last = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&last, kReportPeriod);
        report(test, usb, codec, cpu0, cpu1);
    }
}

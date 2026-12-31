#include "usb_audio.h"

#include <algorithm>
#include <array>

#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "priming.h"
#include "soc/usb_dwc_struct.h"
#include "tinyusb.h"
#include "usb_audio_descriptors.h"

namespace usb_audio {
namespace {

constexpr const char *TAG = "USB_AUDIO";

constexpr size_t kTaskStackBytes = 2560;
constexpr uint8_t kTaskPriority = 15;  // Below the audio task
constexpr int kTaskCore = 0;

constexpr size_t kBlockBytes = sizeof(board_audio::Block);
constexpr size_t kTargetBytes = USB_AUDIO_TARGET_BYTES;
// The queue to the PC gets a block every 2 ms and loses 1 ms at a time: filled to here, it then averages the target
constexpr size_t kInPrefillBytes = kTargetBytes - kBlockBytes / 2;
static_assert(kTargetBytes + kBlockBytes <= CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ);
static_assert(kTargetBytes + kBlockBytes <= CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ);
// TinyUSB aims for half of the queue to the PC
static_assert(kTargetBytes * 2 == CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ);
static_assert(kInPrefillBytes % sizeof(int16_t) == 0);

// Written by TinyUSB's callbacks, which get no context
struct Streams {
    std::atomic<bool> out_open{false};
    std::atomic<bool> in_open{false};
    std::atomic<uint32_t> out_opened{0};
    std::atomic<uint32_t> in_opened{0};
    std::atomic<uint32_t> out_over{0};
};
Streams streams;

Priming priming{kTargetBytes};  // Audio task only

void on_usb_event(tinyusb_event_t *event, void *) {
    // A pulled cable closes no stream by itself
    if (event->id == TINYUSB_EVENT_DETACHED) {
        streams.out_open = false;
        streams.in_open = false;
    }
}

// Full speed on the port that can do high speed: packets of 1 ms, 12 Mbit/s are plenty. At high speed the PC would have
// to send 8000 packets a second, because TinyUSB's DWC2 driver loses packets that are further apart. esp_tinyusb has no
// setting for this. The PC has not looked at the port yet when this runs: it waits 100 ms after a device appears.
void use_full_speed() {
    constexpr uint32_t kFullSpeedOnHighSpeedPhy = 1;
    tud_disconnect();
    USB_DWC_HS.dcfg_reg.devspd = kFullSpeedOnHighSpeedPhy;
    vTaskDelay(pdMS_TO_TICKS(20));
    tud_connect();
}

template <typename T>
bool answer(uint8_t rhport, const tusb_control_request_t *request, T &value) {
    return tud_audio_buffer_and_schedule_control_xfer(rhport, request, &value, sizeof(value));
}

}  // namespace

void Range::add(uint32_t value) {
    if (value < min_.load(std::memory_order_relaxed)) {
        min_.store(value, std::memory_order_relaxed);
    }
    if (value > max_.load(std::memory_order_relaxed)) {
        max_.store(value, std::memory_order_relaxed);
    }
}

void Range::take(uint32_t &min, uint32_t &max) {
    min = min_.exchange(UINT32_MAX, std::memory_order_relaxed);
    max = max_.exchange(0, std::memory_order_relaxed);
    if (min == UINT32_MAX) {
        min = 0;
    }
}

esp_err_t UsbAudio::start() {
    tinyusb_config_t config = {};
    config.port = TINYUSB_PORT_HIGH_SPEED_0;
    config.phy.vbus_monitor_io = -1;
    config.task = {.size = kTaskStackBytes, .priority = kTaskPriority, .xCoreID = kTaskCore};
    config.descriptor.device = &kDeviceDescriptor;
    config.descriptor.qualifier = &kQualifierDescriptor;
    config.descriptor.string = kStrings;
    config.descriptor.string_count = kStringCount;
    config.descriptor.high_speed_config = kConfigurationDescriptor;  // Not used, but this port must have one
    config.descriptor.full_speed_config = kConfigurationDescriptor;
    config.event_cb = on_usb_event;
    ESP_RETURN_ON_ERROR(tinyusb_driver_install(&config), TAG, "TinyUSB");
    use_full_speed();
    return ESP_OK;
}

bool UsbAudio::out_open() const {
    return streams.out_open && tud_ready();
}

uint32_t UsbAudio::out_streams() const {
    return streams.out_opened;
}

void UsbAudio::to_pc(const board_audio::Block &block) {
    if (!streams.in_open || !tud_ready()) {
        return;
    }
    tu_fifo_t *fifo = tud_audio_n_get_ep_in_ff(0);
    if (fifo == nullptr) {
        return;
    }
    const uint32_t opened = streams.in_opened;
    if (opened != in_seen_) {
        in_seen_ = opened;
        in_over_ = 0;
        // Silence first: the driver alone would take seconds to reach the target, close to empty all the while
        static constexpr std::array<uint8_t, kInPrefillBytes> silence{};
        tud_audio_write(silence.data(), silence.size());
    }
    const size_t fill = tu_fifo_count(fifo);
    in_fill_.add(fill);
    // The queue overwrites when it is full, so only what fits is offered
    const size_t room = (tu_fifo_depth(fifo) - fill) & ~size_t{1};
    const size_t bytes = std::min(room, kBlockBytes);
    const size_t written = tud_audio_write(block.data(), bytes);
    in_fill_.add(fill + written);
    if (written < kBlockBytes) {
        in_over_ += (kBlockBytes - written) / sizeof(int16_t);
    }
}

bool UsbAudio::from_pc(board_audio::Block &block) {
    if (!out_open()) {
        block.fill(0);
        return false;
    }
    const uint32_t opened = streams.out_opened;
    if (opened != out_seen_) {
        out_seen_ = opened;
        priming.reset();
        out_under_ = 0;
    }
    const size_t fill = tud_audio_available();
    const bool ready = priming.take(fill, kBlockBytes);
    out_under_ = priming.missed();
    out_fill_.add(fill);
    if (!ready || tud_audio_read(block.data(), kBlockBytes) != kBlockBytes) {
        block.fill(0);
        return false;
    }
    out_fill_.add(fill - kBlockBytes);
    return true;
}

Stats UsbAudio::stats() {
    Stats stats = {};
    stats.mounted = tud_ready();
    stats.high_speed = tud_speed_get() == TUSB_SPEED_HIGH;
    stats.out_open = out_open();
    stats.in_open = streams.in_open && tud_ready();
    stats.out_under = out_under_;
    stats.out_over = streams.out_over;
    stats.in_over = in_over_;
    out_fill_.take(stats.out_fill_min, stats.out_fill_max);
    in_fill_.take(stats.in_fill_min, stats.in_fill_max);
    stats.feedback = 0;  // The driver does not tell what it computes from the queue
    const TaskHandle_t task = xTaskGetHandle("TinyUSB");
    stats.stack_free = task != nullptr ? uxTaskGetStackHighWaterMark(task) : 0;
    return stats;
}

}  // namespace usb_audio

// TinyUSB's callbacks. All run in its task, except rx_done in the interrupt.

bool tud_audio_set_itf_cb(uint8_t, const tusb_control_request_t *request) {
    using usb_audio::streams;
    const uint8_t interface = TU_U16_LOW(request->wIndex);
    const bool open = TU_U16_LOW(request->wValue) != 0;
    if (interface == usb_audio::kOutInterface) {
        if (open) {
            streams.out_over = 0;
            ++streams.out_opened;
        }
        streams.out_open = open;
    } else if (interface == usb_audio::kInInterface) {
        if (open) {
            ++streams.in_opened;
        }
        streams.in_open = open;
    }
    return true;
}

bool tud_audio_rx_done_isr(uint8_t, uint16_t, uint8_t, uint8_t, uint8_t) {
    // The audio task reads, never this: the feedback comes from how full the queue is
    if (tud_audio_available() >= CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ) {
        usb_audio::streams.out_over.fetch_add(1, std::memory_order_relaxed);
    }
    return true;
}

void tud_audio_feedback_params_cb(uint8_t, uint8_t, audio_feedback_params_t *params) {
    params->method = AUDIO_FEEDBACK_METHOD_FIFO_COUNT;
    params->sample_freq = board_audio::kSampleRateHz;
    params->fifo_count.fifo_threshold = usb_audio::kTargetBytes;
}

// The clock source. The driver learns the rate for its packets to the PC from the answer, so it must go through it
bool tud_audio_get_req_entity_cb(uint8_t rhport, const tusb_control_request_t *request) {
    if (TU_U16_HIGH(request->wIndex) != usb_audio::kClockId) {
        return false;
    }
    const uint8_t control = TU_U16_HIGH(request->wValue);
    if (control == AUDIO20_CS_CTRL_SAM_FREQ && request->bRequest == AUDIO20_CS_REQ_CUR) {
        audio20_control_cur_4_t rate = {.bCur = board_audio::kSampleRateHz};
        return usb_audio::answer(rhport, request, rate);
    }
    if (control == AUDIO20_CS_CTRL_SAM_FREQ && request->bRequest == AUDIO20_CS_REQ_RANGE) {
        audio20_control_range_4_n_t(1) range = {};
        range.wNumSubRanges = 1;
        range.subrange[0].bMin = board_audio::kSampleRateHz;
        range.subrange[0].bMax = board_audio::kSampleRateHz;
        return usb_audio::answer(rhport, request, range);
    }
    if (control == AUDIO20_CS_CTRL_CLK_VALID && request->bRequest == AUDIO20_CS_REQ_CUR) {
        audio20_control_cur_1_t valid = {.bCur = 1};
        return usb_audio::answer(rhport, request, valid);
    }
    return false;
}

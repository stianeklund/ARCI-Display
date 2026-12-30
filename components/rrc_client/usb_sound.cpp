#include "usb_sound.h"

#include <cinttypes>

#include "esp_heap_caps.h"
#include "esp_log.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_USB";

}  // namespace

void UsbSound::start() {
    const esp_err_t ret = usb_.start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "No USB sound card: %s", esp_err_to_name(ret));
        return;
    }
    running_ = true;
}

void UsbSound::block(const board_audio::Block &sound) {
    if (!running_) {
        return;
    }
    usb_.to_pc(sound);
    // What the PC plays is read, or it would fill the queue, and ends here. Nothing from the PC may reach the
    // microphone's path, PTT or the radio
    board_audio::Block discarded;
    (void)usb_.from_pc(discarded);
}

void UsbSound::report(const Report &report) {
    if (!running_) {
        return;
    }
    const usb_audio::Stats s = usb_.stats();  // Each time: it starts the next period of the fill levels
    if (!s.out_open && !s.in_open) {
        return;
    }
    ESP_LOGI(TAG,
             "mounted=%d speed=%s out_on=%d in_on=%d out_under=%" PRIu32 " out_over=%" PRIu32 " in_over=%" PRIu32
             " in_fill_min=%" PRIu32 " in_fill_max=%" PRIu32 " out_fill_min=%" PRIu32 " out_fill_max=%" PRIu32
             " spk_under=%" PRIu32 " mic_over=%" PRIu32 " frames=%" PRIu32 " lost=%" PRIu32 " late=%" PRIu32
             " ram_free=%u ram_min=%u ram_block=%u stack_usb=%" PRIu32 " overflow=%" PRIu32 " underrun=%" PRIu32
             " gap_filled=%" PRIu32 " queue_min=%" PRIu32 " queue_max=%" PRIu32,
             s.mounted, s.high_speed ? "hs" : "fs", s.out_open, s.in_open, s.out_under, s.out_over, s.in_over,
             s.in_fill_min, s.in_fill_max, s.out_fill_min, s.out_fill_max, report.speaker_underruns,
             report.mic_overruns, report.received.frames, report.received.lost, report.received.late,
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)), s.stack_free,
             report.received.overflow, report.received.underrun, report.received.gap_filled, report.received.queue_min,
             report.received.queue_max);
}

}  // namespace rrc

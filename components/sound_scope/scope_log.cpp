#include "scope_log.h"

#include <array>
#include <atomic>
#include <cinttypes>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "rrc_client.h"

namespace sound_scope::log {
namespace {

constexpr const char *TAG = "SOUND_SCOPE";

// Since the last report. A sample that comes in while it is written may be lost
struct Times {
    std::atomic<uint32_t> count{0};
    std::atomic<uint32_t> sum_us{0};
    std::atomic<uint32_t> max_us{0};
};

std::array<Times, static_cast<size_t>(Part::kCount)> times;
std::atomic<uint32_t> skips{0};
std::atomic<uint32_t> waterfall_skips{0};

void report(const rrc::AudioCounters &client) {
    std::array<uint32_t, times.size()> count{}, mean{}, max{};
    for (size_t i = 0; i < times.size(); ++i) {
        count[i] = times[i].count.exchange(0, std::memory_order_relaxed);
        const uint32_t sum = times[i].sum_us.exchange(0, std::memory_order_relaxed);
        max[i] = times[i].max_us.exchange(0, std::memory_order_relaxed);
        mean[i] = count[i] > 0 ? sum / count[i] : 0;
    }
    const auto of = [](Part part) { return static_cast<size_t>(part); };
    const size_t sound = of(Part::kSound), draw = of(Part::kDraw), call = of(Part::kCopyCall),
                 curve = of(Part::kCurveDone), waterfall = of(Part::kWaterfallDone);
    ESP_LOGI(TAG,
             "mean/max us: sound %" PRIu32 "/%" PRIu32 ", draw %" PRIu32 "/%" PRIu32 ", copy call %" PRIu32 "/%" PRIu32
             ", curve done %" PRIu32 "/%" PRIu32 ", waterfall done %" PRIu32 "/%" PRIu32,
             mean[sound], max[sound], mean[draw], max[draw], mean[call], max[call], mean[curve], max[curve],
             mean[waterfall], max[waterfall]);
    ESP_LOGI(TAG,
             "curve_copies=%" PRIu32 " skipped=%" PRIu32 " waterfall_copies=%" PRIu32 " waterfall_skipped=%" PRIu32
             " dropped_samples=%" PRIu32 " ram_free=%u spk_under=%" PRIu32 " mic_over=%" PRIu32 " frames=%" PRIu32
             " lost=%" PRIu32 " late=%" PRIu32 " overflow=%" PRIu32 " underrun=%" PRIu32 " gap_filled=%" PRIu32
             " queue_min=%" PRIu32 " queue_max=%" PRIu32,
             count[curve], skips.exchange(0, std::memory_order_relaxed), count[waterfall],
             waterfall_skips.exchange(0, std::memory_order_relaxed), rrc_client_sound_dropped(),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)), client.speaker_underruns,
             client.mic_overruns, client.frames, client.lost, client.late, client.overflow, client.underrun,
             client.gap_filled, client.queue_min, client.queue_max);
}

}  // namespace

void start() {
    rrc_client_set_report_hook(report);
}

void took(Part part, int64_t us) {
    Times &t = times[static_cast<size_t>(part)];
    const auto value = static_cast<uint32_t>(us);
    t.count.fetch_add(1, std::memory_order_relaxed);
    t.sum_us.fetch_add(value, std::memory_order_relaxed);
    if (value > t.max_us.load(std::memory_order_relaxed)) {
        t.max_us.store(value, std::memory_order_relaxed);
    }
}

void skipped() {
    skips.fetch_add(1, std::memory_order_relaxed);
}

void waterfall_skipped() {
    waterfall_skips.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace sound_scope::log

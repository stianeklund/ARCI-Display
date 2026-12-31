// The vector unit cannot be tested on the PC. test/rrc_client/test_dot_product.cpp has a model of the routine.
#include "dot_check.h"

#include <algorithm>
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "dot_product.h"
#include "esp_cpu.h"
#include "esp_log.h"
#include "esp_random.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_DOT";

// Of the upsampler (24), the downsampler (48 to 144) and the sound scope (64)
constexpr size_t kCounts[] = {24, 48, 64, 72, 96, 144};
constexpr size_t kMaxCount = 144;
constexpr size_t kAlignments = kTapAlignment / sizeof(int16_t);
constexpr unsigned kRounds = 30;
constexpr unsigned kTimedRuns = 20;

alignas(kTapAlignment) int16_t taps[kMaxCount];
alignas(kTapAlignment) int16_t samples[kMaxCount + 2 * kAlignments];  // Also around the window, which must not count

// Any values, the two extremes in any order, or the lowest only, whose sum is the largest
void fill(int16_t *values, size_t count, unsigned round) {
    for (size_t i = 0; i < count; ++i) {
        const uint32_t random = esp_random();
        values[i] = round % 3 == 0   ? static_cast<int16_t>(random)
                    : round % 3 == 1 ? (random & 1 ? INT16_MAX : INT16_MIN)
                                     : INT16_MIN;
    }
}

unsigned count_differences(size_t count) {
    unsigned differences = 0;
    for (unsigned round = 0; round < kRounds; ++round) {
        fill(taps, std::size(taps), round);
        fill(samples, std::size(samples), round);
        for (size_t start = 0; start < kAlignments; ++start) {
            differences += dot(taps, samples + start, count) != dot_plain(taps, samples + start, count);
        }
    }
    return differences;
}

// The best of several runs: without interrupts and with all in the cache. From an odd address, like most windows
template <typename Dot>
uint32_t cycles_of(Dot function, size_t count) {
    uint32_t best = UINT32_MAX;
    for (unsigned run = 0; run < kTimedRuns; ++run) {
        const uint32_t start = esp_cpu_get_cycle_count();
        const int32_t sum = function(taps, samples + 1, count);
        asm volatile("" : : "r"(sum));  // Needed before the time is taken
        best = std::min<uint32_t>(best, esp_cpu_get_cycle_count() - start);
    }
    return best;
}

}  // namespace

void dot_check_run() {
    for (const size_t count : kCounts) {
        const unsigned differences = count_differences(count);
        const uint32_t plain = cycles_of(dot_plain, count);
        const uint32_t vector = cycles_of(dot, count);
        if (differences == 0) {
            ESP_LOGI(TAG, "%u taps: same results, cycles: C %" PRIu32 ", vector %" PRIu32, static_cast<unsigned>(count),
                     plain, vector);
        } else {
            ESP_LOGE(TAG, "%u taps: %u of %u results DIFFER, cycles: C %" PRIu32 ", vector %" PRIu32,
                     static_cast<unsigned>(count), differences, static_cast<unsigned>(kRounds * kAlignments), plain,
                     vector);
        }
    }
}

}  // namespace rrc

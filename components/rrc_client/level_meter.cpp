#include "level_meter.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace rrc {
namespace {

constexpr float kFullScale = 32768.0f;

float dbfs(uint32_t steps) {
    if (steps == 0) {
        return LevelMeter::kFloorDb;
    }
    return std::max(20.0f * std::log10(static_cast<float>(steps) / kFullScale), LevelMeter::kFloorDb);
}

}  // namespace

void LevelMeter::add(std::span<const int16_t> samples) {
    while (!samples.empty()) {
        // As far as the window goes. Here and not in the members, which the compiler would write with each sample
        const std::span<const int16_t> piece = samples.first(std::min<size_t>(samples.size(), kWindowSamples - count_));
        uint32_t peak = peak_;
        uint64_t squares = squares_;
        for (const int16_t sample : piece) {
            const int32_t value = sample;
            peak = std::max(peak, static_cast<uint32_t>(std::abs(value)));
            squares += static_cast<uint32_t>(value * value);
        }
        peak_ = peak;
        squares_ = squares;
        count_ += piece.size();
        samples = samples.subspan(piece.size());
        if (count_ == kWindowSamples) {
            const float mean = static_cast<float>(squares_) / static_cast<float>(kWindowSamples);
            const auto rms = static_cast<uint32_t>(std::sqrt(mean) + 0.5f);
            latest_.store(peak_ << 16 | rms, std::memory_order_relaxed);
            peak_ = 0;
            squares_ = 0;
            count_ = 0;
        }
    }
}

LevelMeter::Level LevelMeter::read() const {
    const uint32_t latest = latest_.load(std::memory_order_relaxed);
    return {.peak_dbfs = dbfs(latest >> 16), .rms_dbfs = dbfs(latest & 0xffff)};
}

}  // namespace rrc

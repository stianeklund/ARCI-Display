#pragma once

#include <cmath>
#include <cstdint>

// A sine at 48 kHz that goes on without a step for as long as it is asked. No ESP-IDF headers.
class ToneSource {
public:
    static constexpr float kAmplitude = 8000.0F;

    explicit constexpr ToneSource(uint32_t hertz)
        : step_(static_cast<uint32_t>((uint64_t{hertz} << 32) / 48000)) {}

    int16_t next() {
        constexpr float kRadiansPerCount = 6.28318530718F / 4294967296.0F;
        const int16_t sample =
            static_cast<int16_t>(std::lround(kAmplitude * std::sin(static_cast<float>(phase_) * kRadiansPerCount)));
        phase_ += step_;  // Wraps once a period
        return sample;
    }

private:
    uint32_t step_;
    uint32_t phase_ = 0;
};

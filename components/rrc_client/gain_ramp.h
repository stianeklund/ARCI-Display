#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace rrc {

inline constexpr uint8_t kVolumeSteps = 20;
inline constexpr int32_t kUnityGain = 1 << 15;  // Q15

namespace detail {
// 2.5 dB a step down from unity at kVolumeSteps, 0 for step 0
constexpr std::array<int32_t, kVolumeSteps + 1> volume_gains() {
    constexpr double kStepDown = 0.7498942093324559;  // 10 ^ (-2.5 / 20)
    std::array<int32_t, kVolumeSteps + 1> gains{};
    double gain = kUnityGain;
    for (int step = kVolumeSteps; step > 0; --step, gain *= kStepDown) {
        gains[step] = static_cast<int32_t>(gain + 0.5);
    }
    return gains;
}
}  // namespace detail

inline constexpr auto kVolumeGains = detail::volume_gains();

constexpr int32_t volume_gain(uint8_t step) {
    return kVolumeGains[step < kVolumeSteps ? step : kVolumeSteps];
}

// A level that goes to its target sample by sample, so that a change does not click. From silence to unity takes
// 21 ms at 48 kHz.
class GainRamp {
public:
    static constexpr int32_t kStep = 32;

    // At once, for the start
    void set(int32_t gain) { gain_ = target_ = gain; }
    void aim(int32_t target) { target_ = target; }

    // The gain of the next sample
    int32_t next() {
        if (gain_ < target_) {
            gain_ = target_ - gain_ > kStep ? gain_ + kStep : target_;
        } else if (gain_ > target_) {
            gain_ = gain_ - target_ > kStep ? gain_ - kStep : target_;
        }
        return gain_;
    }

    // As `count` calls of next()
    void skip(size_t count) {
        const int32_t most = static_cast<int32_t>(count) * kStep;
        gain_ += std::clamp(target_ - gain_, -most, most);
    }

    // It has arrived: next() gives the same gain from here on
    bool settled() const { return gain_ == target_; }

    // It changes nothing, now and from here on
    bool unity() const { return gain_ == kUnityGain && target_ == kUnityGain; }

    // Nothing left to hear, now and from here on
    bool silent() const { return gain_ == 0 && target_ == 0; }

private:
    int32_t gain_ = kUnityGain;
    int32_t target_ = kUnityGain;
};

}  // namespace rrc

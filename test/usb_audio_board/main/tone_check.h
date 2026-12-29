#pragma once

#include <cmath>
#include <cstdint>

// Finds sound lost, repeated or replaced in a sine of known frequency at 48 kHz: every sample follows from the two
// before it, x[n] = 2cos(w) x[n-1] - x[n-2]. No ESP-IDF headers.
class ToneCheck {
public:
    explicit ToneCheck(uint32_t hertz) : factor_(2.0F * std::cos(6.28318530718F * static_cast<float>(hertz) / 48000.0F)) {}

    void add(int16_t sample) {
        const float x = sample;
        const bool off = std::fabs(x - factor_ * last_ + before_) > kLimit;
        before_ = last_;
        last_ = x;

        quiet_ = std::abs(static_cast<int>(sample)) < kSilenceLevel ? quiet_ + 1 : 0;
        if (quiet_ >= kSilenceSamples) {
            // The tone is gone. What disturbed it on the way out was the stop itself
            if (armed_) {
                ++dropouts_;
            }
            disarm();
            quiet_ = kSilenceSamples;
            return;
        }
        if (!armed_) {
            // Silence is free of steps too, so it does not count towards the start
            steady_ = off || quiet_ >= kQuietInTone ? 0 : steady_ + 1;
            armed_ = steady_ >= kArmSamples;
            return;
        }
        if (off) {
            pending_ = true;
            calm_ = 0;
        } else if (pending_ && ++calm_ >= kConfirmSamples) {
            ++glitches_;
            pending_ = false;
        }
    }

    void reset() {
        disarm();
        before_ = 0;
        last_ = 0;
        quiet_ = 0;
        glitches_ = 0;
        dropouts_ = 0;
    }

    uint32_t glitches() const { return glitches_; }
    uint32_t dropouts() const { return dropouts_; }

private:
    // Above the rounding and +-1 LSB of noise (below 10), below the smallest step of a lost sample (about 125)
    static constexpr float kLimit = 60.0F;
    static constexpr int kSilenceLevel = 200;
    static constexpr uint32_t kQuietInTone = 8;          // Longer than the tone stays near zero
    static constexpr uint32_t kSilenceSamples = 480;     // 10 ms
    static constexpr uint32_t kArmSamples = 4800;        // 100 ms
    // A disturbance counts once it has been calm for longer than it takes to see that the tone stopped. Steps closer
    // together than this are one glitch
    static constexpr uint32_t kConfirmSamples = 600;
    static_assert(kConfirmSamples > kSilenceSamples);

    void disarm() {
        armed_ = false;
        pending_ = false;
        steady_ = 0;
        calm_ = 0;
    }

    float factor_;
    float before_ = 0;
    float last_ = 0;
    uint32_t quiet_ = 0;
    uint32_t steady_ = 0;
    uint32_t calm_ = 0;
    uint32_t glitches_ = 0;
    uint32_t dropouts_ = 0;
    bool armed_ = false;
    bool pending_ = false;
};

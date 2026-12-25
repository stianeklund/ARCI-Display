#include "meter_ballistics.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>

namespace radio {
namespace {
constexpr int kSwr3 = 15;  // Dots
constexpr uint32_t kHighSwrHoldMs = 2000;
constexpr uint32_t kMinPeakIntervalMs = 10, kMaxPeakIntervalMs = 1000;
}  // namespace

void MeterBallistics::Bar::set(int dots) {
    sample = dots;
    highest = std::max(highest, dots);
}

void MeterBallistics::Bar::step(Speed speed) {
    constexpr int kSnap = 16;  // So close the bar jumps, or it would creep for a long time
    const int distance = sample * 256 - level;
    if (distance > -kSnap && distance < kSnap) {
        level += distance;
    } else if (distance > 0) {
        level += std::max(distance * speed.rise / 256, 1);
    } else {
        level -= std::max(-distance * speed.fall / 256, 1);
    }
    highest = sample;
}

void MeterBallistics::set_options(const Options &options) {
    const uint32_t interval = options.peak_interval_ms;
    const bool valid = interval >= kMinPeakIntervalMs && interval <= kMaxPeakIntervalMs;
    const uint32_t previous = options_.peak_interval_ms;
    options_ = options;
    if (!valid) options_.peak_interval_ms = previous;
    idle_ = false;
}

void MeterBallistics::set_transmit(bool transmit) {
    if (transmit == transmit_) return;
    transmit_ = transmit;
    clear();
}

void MeterBallistics::clear() {
    main_ = alc_ = compression_ = swr_ = {};
    peak_ = 0;
    high_swr_ = false;
    idle_ = false;
}

void MeterBallistics::sample(Reading reading, int dots) {
    if ((reading == Reading::Signal) == transmit_) return;
    dots = std::clamp(dots, 0, kFullScale);
    switch (reading) {
        case Reading::Signal:
        case Reading::Power: main_.set(dots); break;
        case Reading::Swr:
            // Between words it falls to 0. The first segment would flicker
            swr_.set(swr_.sample > 0 ? std::max(dots, 1) : dots);
            break;
        case Reading::Compression: compression_.set(dots); break;
        case Reading::Alc: alc_.set(dots); break;
    }
    idle_ = false;
}

void MeterBallistics::tick(uint32_t now_ms) {
    const int highest_power = main_.highest, highest_swr = swr_.highest;
    if (peak_ == main_.dots()) peak_since_ = now_ms;  // The hold starts when the bar leaves the mark
    step_bars();
    step_peak(highest_power, now_ms);
    step_high_swr(highest_swr, now_ms);

    idle_ = main_.resting() && alc_.resting() && compression_.resting() && swr_.resting() &&
            (!options_.peak_hold || peak_ == main_.dots()) && !high_swr_;
}

// A bar that would pass the limit waits, and is the first one in the next tick. One that is too long even for a whole
// tick goes a part of its way
void MeterBallistics::step_bars() {
    constexpr Speed kAtOnce = {256, 256};
    constexpr Speed kSignal = {128, 32};
    constexpr Speed kProcessor = {256, 23};  // Falls a quarter of the distance in three ticks
    const struct {
        Bar &bar;
        Speed speed;
    } bars[] = {{main_, options_.smoothing && !transmit_ ? kSignal : kAtOnce},
                {alc_, kProcessor},
                {compression_, kProcessor},
                {swr_, kAtOnce}};

    const size_t first = first_bar_;
    first_bar_ = 0;
    bool waiting = false;
    int moved = 0;
    for (size_t i = 0; i < std::size(bars); i++) {
        const size_t index = (first + i) % std::size(bars);
        const auto &[bar, speed] = bars[index];
        Bar next = bar;
        next.step(speed);
        int distance = std::abs(next.dots() - bar.dots());
        if (moved == 0 && distance > most_dots_) {
            distance = most_dots_;
            next.level = bar.level + (next.level > bar.level ? distance : -distance) * 256;
        }
        if (moved + distance <= most_dots_) {
            bar = next;
            moved += distance;
        } else if (!waiting) {
            waiting = true;
            first_bar_ = index;
        }
    }
}

void MeterBallistics::step_peak(int highest_power, uint32_t now_ms) {
    if (!options_.peak_hold) {
        peak_ = 0;
        return;
    }
    const int bar = main_.dots();
    const int reached = transmit_ && options_.pep ? std::max(bar, highest_power) : bar;
    if (reached > peak_) {
        peak_ = reached;
        peak_since_ = now_ms;
    } else if (now_ms - peak_since_ >= options_.peak_interval_ms) {
        peak_ = std::max(peak_ - 1, bar);
        peak_since_ = now_ms;
    }
}

void MeterBallistics::step_high_swr(int highest_swr, uint32_t now_ms) {
    if (highest_swr > kSwr3) {
        high_swr_ = true;
        high_swr_at_ = now_ms;
    } else if (now_ms - high_swr_at_ >= kHighSwrHoldMs) {
        high_swr_ = false;
    }
}

MeterBallistics::Fractions MeterBallistics::fractions() const {
    const float bar = main_.fraction(), peak = static_cast<float>(peak_) / kFullScale;
    Fractions fractions = {.alc = alc_.fraction(),
                           .compression = compression_.fraction(),
                           .swr = swr_.fraction(),
                           .high_swr = high_swr_};
    (transmit_ ? fractions.power : fractions.signal) = bar;
    (transmit_ ? fractions.power_peak : fractions.signal_peak) = peak;
    return fractions;
}

MeterBallistics::Dots MeterBallistics::dots() const {
    return {.signal_or_power = main_.dots(),
            .peak = peak_,
            .alc = alc_.dots(),
            .compression = compression_.dots(),
            .swr = swr_.dots()};
}

}  // namespace radio

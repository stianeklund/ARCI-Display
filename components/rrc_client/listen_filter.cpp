#include "listen_filter.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

#include "board_audio_format.h"

namespace rrc {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
// In sample steps: a state below this is nothing, and left to fall it would end in subnormal numbers, which are slow
constexpr float kSilent = 1e-10f;
// Of the filtered sound before the volume, which may bring back what is past full scale. Far above what a filter makes
// of full scale sound, and times unity gain it fits 32 bits
constexpr float kMostFiltered = 65535;

// The order of the Butterworth low-pass that a narrow filter is made of
constexpr unsigned kNarrowOrder = 5;

// A wide filter is made of two elliptic low-passes with their passband edge at 1, from scipy.signal.ellipap. Of each
// pair of poles: its frequency, 1 / Q, and the square of its frequency over that of the pair of zeros
struct Pair {
    float frequency, k, zeros;
};
constexpr Pair kHighPass[] = {  // ellipap(4, 0.3, 35), turned into a high-pass
    {0.7505205f, 1.4137057f, 0.0438699f},
    {1.0564533f, 0.2774834f, 0.4195983f},
};
constexpr Pair kLowPass[] = {  // ellipap(8, 0.2, 57)
    {0.4909256f, 1.5554490f, 0.0137740f},
    {0.7823200f, 0.5643629f, 0.2296585f},
    {0.9494487f, 0.1909812f, 0.5842208f},
    {1.0099382f, 0.0456001f, 0.7821310f},
};
// The sections give unity where these are at the bottom of their ripple: all of it 0.3 + 0.2 dB down, so that the
// most is unity
constexpr float kRippleGain = 0.9440609f;

int32_t rounded(float value, float low, float high) {
    const float limited = std::clamp(value, low, high);
    return static_cast<int32_t>(limited + std::copysign(0.5f, limited));
}

int16_t to_sample(float value) {
    return static_cast<int16_t>(rounded(value, -32768.0f, 32767.0f));
}

int16_t clipped(int32_t value) {
    return static_cast<int16_t>(std::clamp<int32_t>(value, INT16_MIN, INT16_MAX));
}

}  // namespace

// The edges are warped as the bilinear transform needs them
ListenFilter::Design ListenFilter::design(uint16_t low_hz, uint16_t high_hz) {
    constexpr float kPerHz = kPi / static_cast<float>(board_audio::kSampleRateHz);
    const float low = std::tan(kPerHz * static_cast<float>(low_hz));
    const float high = std::tan(kPerHz * static_cast<float>(high_hz));

    Design design;
    const auto add = [&design](const Shape &shape) { design.shapes[design.sections++] = shape; };
    // Wide: a high-pass and a low-pass of their own, far enough apart to leave each other alone
    if (high_hz > 3 * low_hz) {
        // A change to or from the other kind fades over because the number of sections differs
        static_assert(std::size(kHighPass) + std::size(kLowPass) == kMaxSections && kMaxSections != kNarrowOrder);
        for (const Pair &pair : kHighPass) {
            add({.g = low / pair.frequency, .k = pair.k, .gain = 1, .mix = {1, -pair.k, pair.zeros - 1}});
        }
        for (const Pair &pair : kLowPass) {
            add({.g = high * pair.frequency,
                 .k = pair.k,
                 .gain = 1,
                 .mix = {pair.zeros, -pair.zeros * pair.k, 1 - pair.zeros}});
        }
        design.shapes[0].gain = kRippleGain;
        return design;
    }

    // Narrow: the Butterworth low-pass turned into a band-pass
    const float center_squared = low * high;
    const float width = high - low;
    // Each pair of poles of the low-pass gives two sections
    for (unsigned i = 0; i < kNarrowOrder / 2; ++i) {
        const float angle = kPi * (0.5f + static_cast<float>(2 * i + 1) / static_cast<float>(2 * kNarrowOrder));
        const std::complex<float> half = 0.5f * width * std::complex<float>(std::cos(angle), std::sin(angle));
        const std::complex<float> first = half - std::sqrt(half * half - center_squared);
        // The other root from the product of the two: as a difference it would lose digits
        const std::complex<float> second = center_squared / first;
        for (const std::complex<float> pole : {first, second}) {
            const float g = std::abs(pole);
            add({.g = g, .k = -2.0f * pole.real() / g, .gain = width / g});
        }
    }
    // The order is odd: the real pole gives one
    const float g = std::sqrt(center_squared);
    add({.g = g, .k = width / g, .gain = width / g});
    return design;
}

bool ListenFilter::set(uint16_t low_hz, uint16_t high_hz) {
    if (!valid(low_hz, high_hz)) {
        return false;
    }
    publish(design(low_hz, high_hz));
    return true;
}

void ListenFilter::off() {
    publish({});
}

void ListenFilter::publish(const Design &design) {
    const std::lock_guard lock(writers_);
    designs_[writing_] = design;
    writing_ = shared_.exchange(writing_ | kFresh, std::memory_order_acq_rel) & ~kFresh;
}

void ListenFilter::Filter::Section::derive() {
    a1 = 1.0f / (1.0f + now.g * (now.g + now.k));
    a2 = now.g * a1;
    a3 = now.g * a2;
}

inline float ListenFilter::Filter::Section::step(float sample) {
    // The gain goes in before the state, not after it: then the state is at the level of what comes out, and a new gain
    // cannot blow up what a narrow filter has stored
    const float v0 = now.gain * sample;
    const float v3 = v0 - s2;
    const float v1 = a1 * s1 + a2 * v3;
    const float v2 = s2 + a2 * s1 + a3 * v3;
    s1 = 2.0f * v1 - s1;
    s2 = 2.0f * v2 - s2;
    return now.mix[0] * v0 + now.mix[1] * v1 + now.mix[2] * v2;
}

inline void ListenFilter::Filter::Section::keep(const Section &played) {
    const bool silent = std::fabs(played.s1) + std::fabs(played.s2) < kSilent;
    s1 = silent ? 0.0f : played.s1;
    s2 = silent ? 0.0f : played.s2;
}

void ListenFilter::Filter::start(const Design &design) {
    target_ = design;
    steps_ = 0;
    for (size_t i = 0; i < design.sections; ++i) {
        sections_[i] = {.now = design.shapes[i], .ratio = {}};
        sections_[i].derive();
    }
}

// As many sections are the same kind of filter, so the mix of each stays. In equal ratios, not equal differences: then
// the filters on the way are as well behaved as those at the ends, where straight lines would peak by tens of dB
// between a low and a high band. Square roots give the ratio of a step
void ListenFilter::Filter::glide_to(const Design &design) {
    target_ = design;
    steps_ = kGlideSteps;
    for (size_t i = 0; i < design.sections; ++i) {
        const Shape &to = design.shapes[i];
        Section &section = sections_[i];
        Shape ratio{to.g / section.now.g, to.k / section.now.k, to.gain / section.now.gain};
        for (unsigned halving = 0; halving < kHalvings; ++halving) {
            ratio = {std::sqrt(ratio.g), std::sqrt(ratio.k), std::sqrt(ratio.gain)};
        }
        section.ratio = ratio;
    }
}

void ListenFilter::Filter::run(std::span<float> sound) {
    if (steps_ != 0) {
        --steps_;
        for (size_t i = 0; i < target_.sections; ++i) {
            Section &section = sections_[i];
            if (steps_ != 0) {
                section.now.g *= section.ratio.g;
                section.now.k *= section.ratio.k;
                section.now.gain *= section.ratio.gain;
            } else {
                section.now = target_.shapes[i];  // Without the rounding of the way
            }
            section.derive();
        }
    }
    // As copies on the stack, so that they stay in registers. Two at a time, the second a sample behind the first:
    // each step is a chain of results that wait for one another, and the chip works on the other one meanwhile
    size_t i = 0;
    for (; i + 1 < target_.sections; i += 2) {
        Section first = sections_[i], second = sections_[i + 1];
        float between = first.step(sound.front());
        for (size_t at = 1; at < sound.size(); ++at) {
            const float next = first.step(sound[at]);
            sound[at - 1] = second.step(between);
            between = next;
        }
        sound.back() = second.step(between);
        sections_[i].keep(first);
        sections_[i + 1].keep(second);
    }
    if (i < target_.sections) {
        Section last = sections_[i];
        for (float &sample : sound) {
            sample = last.step(sample);
        }
        sections_[i].keep(last);
    }
}

// A change of the number of sections waits while a fade is under way
void ListenFilter::apply() {
    const Design &wanted = designs_[reading_];
    Filter &latest = filters_[fading_ ? 1 - active_ : active_];
    if (wanted.sections == latest.sections()) {
        latest.glide_to(wanted);
        changed_ = false;
    } else if (!fading_) {
        filters_[1 - active_].start(wanted);
        fading_ = true;
        faded_ = 0;
        settle_ = wanted.sections != 0 ? kSettleSamples : 0;  // The unfiltered sound is there at once
        changed_ = false;
    }
}

void ListenFilter::set_outputs(bool speaker, bool pc) {
    const unsigned heard = (speaker ? 1u << kSpeaker : 0u) | (pc ? 1u << kPc : 0u);
    heard_.store(static_cast<uint8_t>(heard), std::memory_order_relaxed);
}

void ListenFilter::take() {
    if ((shared_.load(std::memory_order_relaxed) & kFresh) != 0) {
        reading_ = shared_.exchange(reading_, std::memory_order_acq_rel) & ~kFresh;
        changed_ = true;
    }
}

bool ListenFilter::idle() const {
    return !fading_ && filters_[active_].sections() == 0 && (!changed_ || designs_[reading_].sections == 0);
}

void ListenFilter::restart() {
    filters_[active_].start(designs_[reading_]);
    changed_ = false;
    fading_ = false;
    warm_ = 0;
}

void ListenFilter::run(std::span<const int16_t> sound, std::span<float> filtered) {
    std::array<float, kPiece> next;
    std::ranges::copy(sound, filtered.begin());
    if (fading_) {
        std::ranges::copy(sound, next.begin());
        filters_[1 - active_].run(std::span(next).first(sound.size()));
    }
    filters_[active_].run(filtered.first(sound.size()));
    if (!fading_) {
        return;
    }
    for (size_t i = 0; i < sound.size(); ++i) {
        if (faded_ >= settle_) {
            const float share = static_cast<float>(faded_ - settle_) / static_cast<float>(kFadeSamples);
            filtered[i] += std::min(share, 1.0f) * (next[i] - filtered[i]);
        }
        ++faded_;
    }
}

void ListenFilter::end_fade() {
    if (fading_ && faded_ >= settle_ + kFadeSamples) {
        active_ = 1 - active_;
        fading_ = false;
    }
}

bool ListenFilter::steady(uint8_t heard) const {
    for (size_t output = 0; output < kOutputs; ++output) {
        if (share_[output] != ((heard >> output & 1) != 0 ? static_cast<int32_t>(kFadeSamples) : 0)) {
            return false;
        }
    }
    return warm_ >= kSettleSamples;
}

void ListenFilter::process(std::span<int16_t> sound) {
    take();
    if (changed_) {
        apply();
    }
    if (!fading_ && filters_[active_].sections() == 0) {
        return;
    }
    std::array<float, kPiece> filtered;
    for (size_t done = 0; done < sound.size(); done += kPiece) {
        const std::span<int16_t> piece = sound.subspan(done, std::min(kPiece, sound.size() - done));
        run(piece, filtered);
        for (size_t i = 0; i < piece.size(); ++i) {
            piece[i] = to_sample(filtered[i]);
        }
    }
    end_fade();
}

void ListenFilter::play(std::span<int16_t> speaker, std::span<int16_t> pc, GainRamp volume) {
    take();
    const uint8_t heard = heard_.load(std::memory_order_relaxed);
    const bool off = idle();
    if (off) {
        // Filtered or not is the same sound now: what each output wants holds at once
        for (size_t output = 0; output < kOutputs; ++output) {
            share_[output] = (heard >> output & 1) != 0 ? static_cast<int32_t>(kFadeSamples) : 0;
        }
        warm_ = kSettleSamples;
    }
    if (off || (heard == 0 && share_[kSpeaker] == 0 && share_[kPc] == 0)) {
        current_ = off;  // Off, there is nothing it could have missed
        std::ranges::copy(speaker, pc.begin());
        for (int16_t &sample : speaker) {
            sample = static_cast<int16_t>(sample * volume.next() >> 15);
        }
        return;
    }
    if (!current_) {
        restart();
        current_ = true;
    } else if (changed_) {
        apply();
    }
    const bool steady = this->steady(heard);
    std::array<float, kPiece> filtered;
    for (size_t done = 0; done < speaker.size(); done += kPiece) {
        const std::span<int16_t> piece = speaker.subspan(done, std::min(kPiece, speaker.size() - done));
        run(piece, filtered);
        for (size_t i = 0; i < piece.size(); ++i) {
            const int32_t wide = piece[i];
            const int32_t narrow = rounded(filtered[i], -kMostFiltered, kMostFiltered);
            if (steady) {  // As below with shares of all or nothing
                pc[done + i] = clipped(share_[kPc] != 0 ? narrow : wide);
                piece[i] = clipped((share_[kSpeaker] != 0 ? narrow : wide) * volume.next() >> 15);
                continue;
            }
            const bool warm = warm_ >= kSettleSamples;
            warm_ += warm ? 0 : 1;
            std::array<int32_t, kOutputs> mixed;
            for (size_t output = 0; output < kOutputs; ++output) {
                int32_t &share = share_[output];
                if ((heard >> output & 1) == 0) {
                    share -= share > 0;
                } else if (warm) {
                    share += share < static_cast<int32_t>(kFadeSamples);
                }
                mixed[output] = wide + (narrow - wide) * share / static_cast<int32_t>(kFadeSamples);
            }
            pc[done + i] = clipped(mixed[kPc]);
            piece[i] = clipped(mixed[kSpeaker] * volume.next() >> 15);
        }
    }
    end_fade();
}

}  // namespace rrc

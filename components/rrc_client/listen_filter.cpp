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

int16_t to_sample(float value) {
    const float limited = std::clamp(value, -32768.0f, 32767.0f);
    return static_cast<int16_t>(limited + std::copysign(0.5f, limited));
}

}  // namespace

// The Butterworth low-pass turned into a band-pass, with the edges warped as the bilinear transform needs them
ListenFilter::Design ListenFilter::design(uint16_t low_hz, uint16_t high_hz) {
    constexpr float kPerHz = kPi / static_cast<float>(board_audio::kSampleRateHz);
    const float low = std::tan(kPerHz * static_cast<float>(low_hz));
    const float high = std::tan(kPerHz * static_cast<float>(high_hz));
    const float centre_squared = low * high;
    const float width = high - low;
    const unsigned order = high_hz > 3 * low_hz ? 7 : 5;

    Design design;
    const auto add = [&](float g, float k) { design.shapes[design.sections++] = {g, k, width / g}; };
    // Each pair of poles of the low-pass gives two sections
    for (unsigned i = 0; i < order / 2; ++i) {
        const float angle = kPi * (0.5f + static_cast<float>(2 * i + 1) / static_cast<float>(2 * order));
        const std::complex<float> half = 0.5f * width * std::complex<float>(std::cos(angle), std::sin(angle));
        const std::complex<float> first = half - std::sqrt(half * half - centre_squared);
        // The other root from the product of the two: as a difference it would lose digits
        const std::complex<float> second = centre_squared / first;
        for (const std::complex<float> pole : {first, second}) {
            const float g = std::abs(pole);
            add(g, -2.0f * pole.real() / g);
        }
    }
    // The order is odd: the real pole gives one
    const float g = std::sqrt(centre_squared);
    add(g, width / g);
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

void ListenFilter::Filter::start(const Design &design) {
    target_ = design;
    steps_ = 0;
    for (size_t i = 0; i < design.sections; ++i) {
        sections_[i] = {.now = design.shapes[i], .ratio = {}};
        sections_[i].derive();
    }
}

// In equal ratios, not equal differences: then the filters on the way are as well behaved as those at the ends, where
// straight lines would peak by tens of dB between a low and a high band. Square roots give the ratio of a step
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
    // Section by section, so that each stays in registers. The gain goes in before the state, not after it: then the
    // state is at the level of what comes out, and a new gain cannot blow up what a narrow filter has stored
    for (size_t i = 0; i < target_.sections; ++i) {
        Section &section = sections_[i];
        const float a1 = section.a1, a2 = section.a2, a3 = section.a3, gain = section.now.gain;
        float s1 = section.s1, s2 = section.s2;
        for (float &sample : sound) {
            const float v3 = gain * sample - s2;
            const float v1 = a1 * s1 + a2 * v3;
            const float v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1;
            s2 = 2.0f * v2 - s2;
            sample = v1;
        }
        const bool silent = std::fabs(s1) + std::fabs(s2) < kSilent;
        section.s1 = silent ? 0.0f : s1;
        section.s2 = silent ? 0.0f : s2;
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

void ListenFilter::process(std::span<int16_t> sound) {
    if ((shared_.load(std::memory_order_relaxed) & kFresh) != 0) {
        reading_ = shared_.exchange(reading_, std::memory_order_acq_rel) & ~kFresh;
        changed_ = true;
    }
    if (changed_) {
        apply();
    }
    Filter &filter = filters_[active_];
    if (!fading_ && filter.sections() == 0) {
        return;
    }
    std::array<float, kPiece> old, next;
    for (size_t done = 0; done < sound.size(); done += kPiece) {
        const std::span<int16_t> piece = sound.subspan(done, std::min(kPiece, sound.size() - done));
        std::ranges::copy(piece, old.begin());
        if (fading_) {
            std::ranges::copy(piece, next.begin());
            filters_[1 - active_].run(std::span(next).first(piece.size()));
        }
        filter.run(std::span(old).first(piece.size()));
        for (size_t i = 0; i < piece.size(); ++i) {
            float value = old[i];
            if (fading_) {
                if (faded_ >= settle_) {
                    const float share = static_cast<float>(faded_ - settle_) / static_cast<float>(kFadeSamples);
                    value += std::min(share, 1.0f) * (next[i] - value);
                }
                ++faded_;
            }
            piece[i] = to_sample(value);
        }
    }
    if (fading_ && faded_ >= settle_ + kFadeSamples) {
        active_ = 1 - active_;
        fading_ = false;
    }
}

}  // namespace rrc

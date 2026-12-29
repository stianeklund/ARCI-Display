#include "rate_converter.h"

#include <algorithm>
#include <cmath>

namespace rrc {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kKaiserBeta = 5.65f;  // 60 dB of stop band
constexpr float kQ15 = 32768.0f;
constexpr unsigned kFactors[] = {2, 3, 4, RateFilters::kMaxFactor};

// Modified Bessel function of the first kind, order 0, by its series
float bessel_i0(float x) {
    float sum = 1.0f, term = 1.0f;
    for (int k = 1; k <= 20; ++k) {
        const float half = x / (2.0f * static_cast<float>(k));
        term *= half * half;
        sum += term;
    }
    return sum;
}

// A sinc that cuts at half the lower rate, under a Kaiser window
void design(unsigned factor, std::span<int16_t> out) {
    std::array<float, RateFilters::kMaxFactor * RateFilters::kTapsPerPhase> taps;
    const size_t count = out.size();
    const float middle = static_cast<float>(count - 1) / 2.0f;
    float sum = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        const float offset = static_cast<float>(i) - middle;  // Never 0: the count is even
        const float angle = kPi * offset / static_cast<float>(factor);
        const float edge = offset / middle;
        const float window = bessel_i0(kKaiserBeta * std::sqrt(std::max(0.0f, 1.0f - edge * edge)));
        taps[i] = std::sin(angle) / angle * window;
        sum += taps[i];
    }
    for (size_t i = 0; i < count; ++i) {
        out[i] = static_cast<int16_t>(std::lround(taps[i] / sum * kQ15));
    }
}

int16_t from_q15(int64_t value) {
    return static_cast<int16_t>(std::clamp<int64_t>((value + (1 << 14)) >> 15, INT16_MIN, INT16_MAX));
}

// Four products a round: most of the audio task's time goes here. The count is a multiple of 4
int32_t dot(const int16_t *a, const int16_t *b, size_t count) {
    static_assert(RateFilters::kTapsPerPhase % 4 == 0);
    int32_t sum = 0;
    for (const int16_t *end = a + count; a != end; a += 4, b += 4) {
        sum += a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    }
    return sum;
}

size_t offset_of(unsigned factor) {
    size_t offset = 0;
    for (const unsigned before : kFactors) {
        if (before >= factor) {
            break;
        }
        offset += before * RateFilters::kTapsPerPhase;
    }
    return offset;
}

}  // namespace

RateFilters::RateFilters() {
    for (const unsigned factor : kFactors) {
        design(factor, std::span(coefficients_).subspan(offset_of(factor), factor * kTapsPerPhase));
    }
}

std::span<const int16_t> RateFilters::coefficients(unsigned factor) const {
    return std::span(coefficients_).subspan(offset_of(factor), factor * kTapsPerPhase);
}

void Upsampler::set_factor(unsigned factor) {
    if (!RateFilters::supports(factor)) {
        return;
    }
    constexpr size_t kTaps = RateFilters::kTapsPerPhase;
    const std::span<const int16_t> coefficients = filters_.coefficients(factor);
    factor_ = factor;
    for (size_t phase = 0; phase < factor; ++phase) {
        for (size_t k = 0; k < kTaps; ++k) {
            phases_[phase * kTaps + k] = coefficients[(kTaps - 1 - k) * factor + phase];  // From the oldest sample on
        }
    }
}

void Upsampler::process(std::span<const int16_t> in, std::span<int16_t> out) {
    constexpr size_t kTaps = RateFilters::kTapsPerPhase;
    size_t at = 0;
    for (const int16_t sample : in) {
        history_[next_] = history_[next_ + kTaps] = sample;
        next_ = (next_ + 1) % kTaps;
        const int16_t *oldest = &history_[next_];
        // Each output sample is between two input samples at its own place: one phase of the filter
        for (unsigned phase = 0; phase < factor_; ++phase) {
            // The magnitudes of a phase add up to less than 1: this cannot overflow
            const int32_t sum = dot(&phases_[phase * kTaps], oldest, kTaps);
            // Times the factor, which makes up for the zeros between the input samples
            out[at++] = from_q15(static_cast<int64_t>(sum) * factor_);
        }
    }
}

void Downsampler::set_factor(unsigned factor) {
    if (RateFilters::supports(factor)) {
        factor_ = factor;
        coefficients_ = filters_.coefficients(factor);
    }
}

void Downsampler::reset() {
    history_.fill(0);
}

void Downsampler::process(std::span<const int16_t> in, std::span<int16_t> out) {
    size_t at = 0;
    for (int16_t &result : out) {
        for (unsigned i = 0; i < factor_; ++i) {
            history_[next_] = history_[next_ + kHistory] = in[at++];
            next_ = (next_ + 1) % kHistory;
        }
        // The filter is symmetric, so it does not matter which end it starts at
        const int16_t *oldest = &history_[next_ + kHistory - coefficients_.size()];
        // The magnitudes add up to less than 2: this cannot overflow
        result = from_q15(dot(coefficients_.data(), oldest, coefficients_.size()));
    }
}

}  // namespace rrc

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "dot_product.h"

// Sound between the codec's rate and the rate of a coding, which is the codec's divided by a factor: a low-pass FIR
// filter in polyphase form. No ESP-IDF headers, no allocation.
//
// The filter cuts at half the lower rate. Up to 0.4 of that rate the gain is flat, from 0.6 of it on images and
// aliases are 55 dB down. It delays by (factor * kTapsPerPhase - 1) / 2 samples of the higher rate: 1.5 ms between 8
// and 48 kHz, 0.5 ms between 24 and 48 kHz.
namespace rrc {

// The coefficients for each factor. Computing them takes float math, so make one of these outside the audio task
class RateFilters {
public:
    static constexpr size_t kTapsPerPhase = 24;
    static constexpr unsigned kMaxFactor = 6;

    RateFilters();

    static constexpr bool supports(unsigned factor) {
        return factor == 2 || factor == 3 || factor == 4 || factor == kMaxFactor;
    }
    // factor * kTapsPerPhase values of Q15 that add up to 1. The factor must be supported
    std::span<const int16_t> coefficients(unsigned factor) const;

private:
    static constexpr size_t kCoefficients = (2 + 3 + 4 + kMaxFactor) * kTapsPerPhase;
    static_assert(kTapsPerPhase * sizeof(int16_t) % kTapAlignment == 0);  // So each filter and phase starts aligned

    alignas(kTapAlignment) std::array<int16_t, kCoefficients> coefficients_{};
};

// To the higher rate
class Upsampler {
public:
    Upsampler(const RateFilters &filters, unsigned factor) : filters_(filters) { set_factor(factor); }

    // The sound before stays, so that the change makes no step. An unsupported factor is ignored
    void set_factor(unsigned factor);
    // out has factor times as many samples as in
    void process(std::span<const int16_t> in, std::span<int16_t> out);

private:
    const RateFilters &filters_;
    unsigned factor_ = 1;
    // The coefficients phase after phase, in the order in which process() takes them
    alignas(kTapAlignment) std::array<int16_t, RateFilters::kMaxFactor * RateFilters::kTapsPerPhase> phases_{};
    // Each sample twice, so that the latest kTapsPerPhase of them are always in one piece
    std::array<int16_t, 2 * RateFilters::kTapsPerPhase> history_{};
    size_t next_ = 0;
};

// To the lower rate
class Downsampler {
public:
    Downsampler(const RateFilters &filters, unsigned factor) : filters_(filters) { set_factor(factor); }

    void set_factor(unsigned factor);
    void reset();
    // in has factor times as many samples as out
    void process(std::span<const int16_t> in, std::span<int16_t> out);

private:
    static constexpr size_t kHistory = RateFilters::kMaxFactor * RateFilters::kTapsPerPhase;

    const RateFilters &filters_;
    std::span<const int16_t> coefficients_;
    unsigned factor_ = 1;
    std::array<int16_t, 2 * kHistory> history_{};
    size_t next_ = 0;
};

}  // namespace rrc

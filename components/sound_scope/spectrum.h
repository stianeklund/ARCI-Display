// The sound processing: 48 kHz sound in, lines of the spectrum out. No ESP-IDF headers: the FFT comes from outside.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sound_scope_types.h"

namespace sound_scope {

constexpr uint32_t kInputHz = 48000;
constexpr uint32_t kDecimation = 4;
constexpr uint32_t kRateHz = kInputHz / kDecimation;
constexpr size_t kFftPoints = 1024;
constexpr size_t kHop = 200;  // 60 lines a second
constexpr int kMaxHz = 5000;
constexpr size_t kBins = kMaxHz * kFftPoints / kRateHz + 2;  // The last one only to interpolate to

// A real FFT of kFftPoints in place, as dl_fft packs it: DC and Nyquist real first, then re, im of each bin. The data
// is 16-byte aligned. Takes the data's exponent of 2 and returns the spectrum's
using Transform = int (*)(void *context, int16_t *data, int exponent);

// 48 to 12 kHz behind a low-pass FIR. Flat to 4.8 kHz within 0.5 dB, and what folds into 0 to kMaxHz comes from
// above 7 kHz, where the filter is 50 dB down
class Decimator {
public:
    static constexpr size_t kTaps = 64;
    static constexpr size_t kMaxInput = 512;

    void init();
    void restart();
    // At most kMaxInput samples in; out takes a quarter of them, rounded up
    size_t process(std::span<const int16_t> in, int16_t *out);

private:
    std::array<int16_t, kTaps> taps_{};
    std::array<int16_t, kTaps - 1 + kMaxInput> work_{};
    size_t phase_ = 0;
};

// From sound to one line at a time: how bright each FFT bin is, 0 for noise and below, 255 for 48 dB above
class Spectrum {
public:
    using Line = std::array<uint8_t, kBins>;

    // fft: kFftPoints samples for the transform, kept by the caller
    void init(int16_t *fft, Transform transform, void *context);
    // The frequencies in view. Starts afresh, with the noise of no sound known
    void set_scale(int low_hz, int high_hz);
    // Whose sound follows. Its window starts afresh, so that no line mixes two, and each keeps its own noise floor
    void set_source(Source source);
    // Takes sound until a line is due or the input ends. True with a new line(), and `in` holds what is left
    bool feed(std::span<const int16_t> &in);
    const Line &line() const { return line_; }

private:
    void restart();
    bool push(int16_t sample);
    int fill_fft() const;
    void make_line();
    uint32_t log2_q8(uint32_t value) const;
    int32_t level_q8(int32_t re, int32_t im, int exponent) const;

    static_assert(Decimator::kMaxInput <= kDecimation * 64 * kDecimation);  // What chunk_out_ takes
    Decimator decimator_;
    std::array<int16_t, kDecimation * 64> chunk_out_{};  // What one step of the decimator gives
    size_t chunk_count_ = 0;
    size_t chunk_next_ = 0;
    std::array<int16_t, kFftPoints> samples_{};
    std::array<int16_t, kFftPoints> hann_{};
    size_t next_ = 0;
    size_t fresh_ = 0;
    size_t silent_ = 0;    // Samples of digital silence up to the newest
    size_t unbroken_ = 0;  // Samples since the last stretch of it, up to kFftPoints
    std::array<uint16_t, 64> fraction_{};
    std::array<int32_t, kBins> level_{};
    std::array<uint16_t, kBins> lift_q8_{};
    Line line_{};
    size_t first_bin_ = 0;
    size_t last_bin_ = kBins - 1;
    std::array<int32_t, 2> floor_q8_{-1, -1};  // By Source, -1 while not known
    Source source_ = Source::Radio;
    int16_t *fft_ = nullptr;
    Transform transform_ = nullptr;
    void *context_ = nullptr;
};

}  // namespace sound_scope

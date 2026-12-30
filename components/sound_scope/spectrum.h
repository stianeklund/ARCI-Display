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

// From sound to one line at a time: how bright each FFT bin is, 0 for noise and below, 255 for range_db() above. The
// noise is the floor under the black level, so gain and contrast are relative to it
class Spectrum {
public:
    using Line = std::array<uint8_t, kBins>;

    // fft: kFftPoints samples for the transform, kept by the caller
    void init(int16_t *fft, Transform transform, void *context);
    // The frequencies in view. Starts afresh, with the noise of no sound known
    void set_scale(int low_hz, int high_hz);
    // Whose sound follows. Its window starts afresh, so that no line mixes two, and each keeps its own noise floor
    void set_source(Source source);
    // How it shall look, and where flatten works: between the edges of the filter, on receive. After set_scale() and
    // set_source()
    void set_tuning(const Look &look);
    // The radio's gain has changed, which the noise of the received sound goes with: it is followed fast for a moment
    void follow_fast() {
        fast_[static_cast<size_t>(Source::Radio)] = kFastLines;
        quiet_q8_ = -1;
    }
    // Of the noise of this source, in dB / 256, -1 while not known. For the tests
    int32_t floor_q8() const { return floor_q8_[static_cast<size_t>(source_)]; }
    bool following_fast() const { return fast_[static_cast<size_t>(source_)] > 0; }
    // What flatten takes off a bin now, in dB / 256: below 0 it is raised. For the tests
    int32_t taken_q8(size_t bin) const { return lift_q8_[bin] - add_q8_[bin]; }
    // Takes sound until a line is due or the input ends. True with a new line(), and `in` holds what is left
    bool feed(std::span<const int16_t> &in);
    // For the curve, and for the waterfall unless its colors have another black level
    const Line &line() const { return line_; }
    const Line &shade() const { return drop_q8_ > 0 ? shade_ : line_; }

private:
    static constexpr int32_t kSteps = 192;    // dB, of the histogram: a full-scale sine is 138, and the lift on top
    static constexpr int kFastLines = 30;     // Half a second
    static constexpr size_t kBlockBins = 16;  // Of the blocks that flatten takes the middle of
    static constexpr size_t kMaxBlocks = kBins / kBlockBins;
    static constexpr size_t kCellBins = 2;  // Flatten learns the noise of each pair of bins
    static constexpr size_t kCells = (kBins + kCellBins - 1) / kCellBins;

    void restart();
    bool push(int16_t sample);
    int fill_fft(int32_t &offset) const;
    void take_out_offset(int32_t offset, int exponent);
    void make_line();
    void draw_levels(int32_t black, int32_t range, uint32_t per_range, Line &line) const;
    template <bool kAveraged>
    void take_levels(int exponent, int weight, std::array<uint16_t, kSteps> &count);
    void follow_noise(int32_t median, int32_t low);
    void learn_noise();
    int32_t quiet_of_line() const;
    int32_t heard_q8(size_t cell, int32_t quiet) const;
    void apply_step();
    void take_out(size_t from, size_t to, bool sum);
    void find_middle();
    void forget_noise();
    size_t first_cell() const { return band_first_ / kCellBins; }
    size_t end_cell() const { return (band_end_ + kCellBins - 1) / kCellBins; }
    size_t apply_chunk() const;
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
    // For each bin, beside each other so that a line walks few cache lines: its level in dB / 256, which is also the
    // running value of averaging, and what is added to it, the lift less the slope that flatten takes out
    std::array<uint16_t, kBins> level_{};
    std::array<int16_t, kBins> add_q8_{};
    Line line_{};
    Line shade_{};  // Of the waterfall, where drop_q8_ is not 0
    std::array<uint16_t, kBins> lift_q8_{};
    size_t first_bin_ = 0;
    size_t last_bin_ = kBins - 1;
    std::array<int32_t, 2> floor_q8_{-1, -1};  // By Source, -1 while not known
    Source source_ = Source::Radio;

    // The settings, as of set_tuning()
    int32_t gain_q8_ = 0;
    int32_t drop_q8_ = 0;  // How far below the curve's black that of the waterfall lies
    int32_t range_q8_ = range_db(Tuning{}.contrast) << 8;
    uint32_t per_range_ = 0;  // 255 / range_q8_ in 2^-32, rounded up: the same result as the division
    uint32_t per_shade_ = 0;  // The same for range_q8_ with drop_q8_ below it
    int averaging_ = 0;
    bool was_whole_ = false;  // The last line's window

    // A change of gain: what a fifth of the bins lies below jumps and stays there
    std::array<int32_t, 2> low_q8_{-1, -1};  // By Source
    std::array<uint8_t, 2> fast_{};          // Lines still to follow fast, by Source
    int away_ = 0;                           // Lines in a row above (+) or below (-) the known one
    bool watch_ = true;                      // Not while transmitting

    // Flatten: the level of each cell, as it was heard, above what is quiet in its line; smoothed over time, and what of
    // that is the noise
    std::array<int16_t, kCells> smooth_q8_{};
    std::array<int16_t, kCells> noise_q8_{};
    std::array<int32_t, kMaxBlocks> block_sum_{};  // Of the pass of take_out() that is under way
    size_t band_first_ = 0, band_end_ = 0;         // The bins inside the filter
    size_t blocks_ = 0;                            // 0 where the filter is too narrow or not known
    uint32_t passes_ = 0;                          // Of learning over all cells
    size_t learn_at_ = 0, apply_at_ = 0;           // The chunk of this line
    int32_t quiet_q8_ = -1;                        // Of the lines, as it was lately, -1 while not known
    int32_t middle_q8_ = 0;                        // Of the noise, which stays where it is
    bool middle_known_ = false;
    bool flatten_ = false;
    int16_t *fft_ = nullptr;
    Transform transform_ = nullptr;
    void *context_ = nullptr;
};

}  // namespace sound_scope

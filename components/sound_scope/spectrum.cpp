#include "spectrum.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <numbers>

namespace sound_scope {
namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kCornerHz = 5700;  // Of the decimator's low-pass

constexpr int32_t kDbPerOctaveQ8 = 771;  // 10 log10(2)
constexpr int32_t kMarginQ8 = 3 << 8;    // dB above the median of the noise it is still black
constexpr int32_t kLowestQ8 = 20 << 8;   // Digital silence stays black
constexpr int32_t kFollow = 64;          // Lines: about a second
constexpr int32_t kFastFollow = 6;       // The same while the gain has just changed
// The sound shows a change of gain when what a fifth of the bins lies below is this far from before, for so many lines
// in a row. Speech and keying come back within it sooner
constexpr int32_t kJumpQ8 = 6 << 8;
constexpr int kLinesUp = 60, kLinesDown = 30;
// Flatten
constexpr size_t kLeastBlocks = 4;       // A narrower filter has no slope to speak of
constexpr int32_t kMostFlatQ8 = 12 << 8;
constexpr int kFlatDown = 2, kFlatUp = 4;  // Of the way to a lower or higher noise, 1/4 or 1/16 each time
constexpr size_t kSilentSamples = 64;    // Zeros in a row, 5 ms: digital silence, which sound does not have

// Voices are weak at the top of a wide view
constexpr int kLiftAboveWidthHz = 1500;
constexpr float kLiftFromHz = 300;
constexpr float kLiftDbPerOctave = 5;

int16_t saturate16(int32_t value) {
    return static_cast<int16_t>(std::clamp<int32_t>(value, INT16_MIN, INT16_MAX));
}

}  // namespace

void Decimator::init() {
    constexpr float kCorner = kCornerHz / kInputHz;
    std::array<float, kTaps> h{};
    float sum = 0;
    for (size_t i = 0; i < kTaps; ++i) {
        const float t = static_cast<float>(i) - (kTaps - 1) / 2.0f;  // Never 0: kTaps is even
        const float window = 0.54f - 0.46f * std::cos(2 * kPi * i / (kTaps - 1));
        h[i] = std::sin(2 * kPi * kCorner * t) / (kPi * t) * window;
        sum += h[i];
    }
    for (size_t i = 0; i < kTaps; ++i) {
        taps_[i] = static_cast<int16_t>(std::lround(h[i] / sum * 32768.0f));
    }
    restart();
}

void Decimator::restart() {
    work_.fill(0);
    phase_ = 0;
}

size_t Decimator::process(std::span<const int16_t> in, int16_t *out) {
    // The new samples go behind the last kTaps - 1, so each output reads one straight run
    std::memcpy(work_.data() + kTaps - 1, in.data(), in.size_bytes());
    size_t made = 0;
    size_t i = phase_;
    for (; i < in.size(); i += kDecimation) {
        int32_t sum = 1 << 14;
        for (size_t k = 0; k < kTaps; ++k) {
            sum += taps_[k] * work_[i + k];
        }
        out[made++] = saturate16(sum >> 15);
    }
    phase_ = i - in.size();
    std::memmove(work_.data(), work_.data() + in.size(), (kTaps - 1) * sizeof(int16_t));
    return made;
}

void Spectrum::init(int16_t *fft, Transform transform, void *context) {
    fft_ = fft;
    transform_ = transform;
    context_ = context;
    decimator_.init();
    for (size_t i = 0; i < kFftPoints; ++i) {
        const float turn = 2 * kPi * i / (kFftPoints - 1);
        hann_[i] = static_cast<int16_t>(std::lround(32767.0f * 0.5f * (1 - std::cos(turn))));
    }
    for (size_t i = 0; i < fraction_.size(); ++i) {
        fraction_[i] = static_cast<uint16_t>(std::lround(256.0f * std::log2(1 + (i + 0.5f) / fraction_.size())));
    }
    set_tuning({});
}

void Spectrum::set_scale(int low_hz, int high_hz) {
    first_bin_ = low_hz * kFftPoints / kRateHz;
    last_bin_ = std::min<size_t>(kBins - 1, high_hz * kFftPoints / kRateHz + 1);
    lift_q8_.fill(0);
    if (high_hz - low_hz > kLiftAboveWidthHz) {
        for (size_t k = first_bin_; k <= last_bin_; ++k) {
            const float hz = static_cast<float>(k * kRateHz) / kFftPoints;
            if (hz > kLiftFromHz) {
                lift_q8_[k] = static_cast<uint16_t>(std::lround(256 * kLiftDbPerOctave * std::log2(hz / kLiftFromHz)));
            }
        }
    }
    floor_q8_.fill(-1);
    low_q8_.fill(-1);
    fast_.fill(0);
    band_first_ = band_end_ = blocks_ = 0;
    forget_slope();
    restart();
}

void Spectrum::set_source(Source source) {
    source_ = source;
    restart();
}

void Spectrum::set_tuning(const Look &look) {
    const Tuning &tuning = look.tuning;
    gain_q8_ = tuning.gain_db * 256;
    range_q8_ = range_db(tuning.contrast) << 8;
    per_range_ = static_cast<uint32_t>(((uint64_t{255} << 32) + range_q8_ - 1) / range_q8_);
    averaging_ = tuning.averaging;
    watch_ = !look.transmit;

    size_t first = 0, end = 0;
    if (look.filter_low_hz >= 0 && look.filter_high_hz > look.filter_low_hz) {
        first = std::max<size_t>(first_bin_, look.filter_low_hz * kFftPoints / kRateHz + 1);
        end = std::min<size_t>(last_bin_, look.filter_high_hz * kFftPoints / kRateHz) + 1;
        end = std::max(end, first);
    }
    if (first != band_first_ || end != band_end_) {
        band_first_ = first;
        band_end_ = end;
        const size_t blocks = std::min((end - first) / kBlockBins, kMaxBlocks);
        blocks_ = blocks >= kLeastBlocks ? blocks : 0;
        forget_slope();
    }
    // Received sound only. What was learnt is kept over a transmission
    flatten_ = tuning.flatten && !look.transmit && source_ == Source::Radio && blocks_ > 0;
    if (flatten_ && slope_known_) {
        make_flat();
    } else {
        std::copy(lift_q8_.begin(), lift_q8_.end(), add_q8_.begin());
    }
}

void Spectrum::forget_slope() {
    std::copy(lift_q8_.begin(), lift_q8_.end(), add_q8_.begin());
    slope_known_ = false;
    turn_ = 0;
}

void Spectrum::restart() {
    decimator_.restart();
    samples_.fill(0);
    line_.fill(0);
    chunk_count_ = 0;
    chunk_next_ = 0;
    next_ = 0;
    fresh_ = 0;
    silent_ = 0;
    unbroken_ = 0;
    was_whole_ = false;
    away_ = 0;
}

bool Spectrum::feed(std::span<const int16_t> &in) {
    while (true) {
        while (chunk_next_ < chunk_count_) {
            if (push(chunk_out_[chunk_next_++])) {
                make_line();
                return true;
            }
        }
        if (in.empty()) {
            return false;
        }
        const size_t count = std::min(in.size(), Decimator::kMaxInput);
        chunk_count_ = decimator_.process(in.first(count), chunk_out_.data());
        chunk_next_ = 0;
        in = in.subspan(count);
    }
}

// A line is due every kHop samples at 12 kHz, made of the last kFftPoints
bool Spectrum::push(int16_t sample) {
    samples_[next_] = sample;
    next_ = (next_ + 1) % kFftPoints;
    silent_ = sample == 0 ? silent_ + 1 : 0;
    unbroken_ = silent_ >= kSilentSamples ? 0 : std::min(unbroken_ + 1, kFftPoints);
    if (++fresh_ < kHop) {
        return false;
    }
    fresh_ = 0;
    return true;
}

// The windowed samples, shifted up as far as they go below 16384: the FFT only ever scales down, so weak sound
// would lose its low bits. Returns the data's exponent
int Spectrum::fill_fft() const {
    uint32_t peak = 0;
    for (size_t i = 0; i < kFftPoints; ++i) {
        const int32_t value = (samples_[(next_ + i) % kFftPoints] * hann_[i]) >> 15;
        fft_[i] = static_cast<int16_t>(value);
        peak = std::max(peak, static_cast<uint32_t>(value < 0 ? -value : value));
    }
    const int shift = peak == 0 ? 0 : std::max(0, std::countl_zero(peak) - 18);
    if (shift > 0) {
        for (size_t i = 0; i < kFftPoints; ++i) {
            fft_[i] = static_cast<int16_t>(fft_[i] * (1 << shift));
        }
    }
    return -shift;
}

// log2 of a value above 0, in 1/256
[[gnu::always_inline]] inline uint32_t Spectrum::log2_q8(uint32_t value) const {
    const int top = std::bit_width(value) - 1;
    const uint32_t six = top >= 6 ? value >> (top - 6) : value << (6 - top);
    return (static_cast<uint32_t>(top) << 8) + fraction_[six & 63];
}

// Power of re + j im times 2^exponent, in dB / 256. 0 for none. In the loop over the bins, without a call
[[gnu::always_inline]] inline int32_t Spectrum::level_q8(int32_t re, int32_t im, int exponent) const {
    const uint32_t power = static_cast<uint32_t>(re * re) + static_cast<uint32_t>(im * im);
    if (power == 0) {
        return 0;
    }
    return ((static_cast<int32_t>(log2_q8(power)) + exponent * 512) * kDbPerOctaveQ8) / 256;
}

// The power of each bin as a level, with lift and flatten, and the histogram of them for the noise. Averaged: each
// level moves 1 / 2^weight of the way to the new one, rounded, so that it does not settle below it
template <bool kAveraged>
void Spectrum::take_levels(int exponent, int weight, std::array<uint16_t, kSteps> &count) {
    const int32_t half = 1 << weight >> 1;
    for (size_t k = first_bin_; k <= last_bin_; ++k) {
        int32_t level = k == 0 ? level_q8(fft_[0], 0, exponent) : level_q8(fft_[2 * k], fft_[2 * k + 1], exponent);
        level = level > 0 ? std::max<int32_t>(level + add_q8_[k], 0) : 0;
        if constexpr (kAveraged) {
            const int32_t last = level_[k];
            level = last + ((level - last + half) >> weight);
        }
        level_[k] = static_cast<uint16_t>(level);
        ++count[std::min<int32_t>(level >> 8, kSteps - 1)];
    }
}

void Spectrum::make_line() {
    const int exponent = transform_(context_, fft_, fill_fft());

    // Only a window that holds sound all through tells the noise: else digital silence, before PTT opens the
    // microphone, would be taken for it, and the room after it painted white
    const bool whole = unbroken_ == kFftPoints;
    // Averaging starts from a line that holds sound, which stands as it is
    const int weight = whole && was_whole_ ? averaging_ : 0;
    was_whole_ = whole;

    std::array<uint16_t, kSteps> count{};
    if (weight > 0) {
        take_levels<true>(exponent, weight, count);
    } else {
        take_levels<false>(exponent, 0, count);
    }

    // The noise is the median of the bins in view. What a fifth of them lies below is passed on the way
    const size_t bins = last_bin_ - first_bin_;
    size_t seen = 0;
    int32_t step = 0, low_step = -1;
    for (; step < kSteps - 1; ++step) {
        seen += count[step];
        if (low_step < 0 && seen > bins / 5) {
            low_step = step;
        }
        if (seen > bins / 2) {
            break;
        }
    }
    const auto level_of = [](int32_t at) { return std::max<int32_t>((at << 8) + 128, kLowestQ8); };
    const int32_t median = level_of(step);
    if (whole) {
        follow_noise(median, level_of(low_step < 0 ? step : low_step));
        if (flatten_) {
            track_slope();  // What it takes out counts from the next line on
        }
    }
    const int32_t known = floor_q8_[static_cast<size_t>(source_)];
    const int32_t black = (known < 0 ? median : known) + kMarginQ8 - gain_q8_;
    // Held here, or each byte written would have them read again
    const size_t last = last_bin_;
    const int32_t range = range_q8_;
    const uint32_t per_range = per_range_;
    for (size_t k = first_bin_; k <= last; ++k) {
        const int32_t above = std::clamp<int32_t>(level_[k] - black, 0, range);
        line_[k] = static_cast<uint8_t>((uint64_t{static_cast<uint32_t>(above)} * per_range) >> 32);
    }
}

// Slowly, or what comes and goes would move the noise. After a change of gain fast: told from outside, or seen in the
// low levels, which speech and keying leave near the noise
void Spectrum::follow_noise(int32_t median, int32_t low) {
    const size_t source = static_cast<size_t>(source_);
    int32_t &known = floor_q8_[source];
    int32_t &known_low = low_q8_[source];
    if (known < 0) {
        known = median;
        known_low = low;
        return;
    }
    const int32_t off = low - known_low;
    if (watch_ && off > kJumpQ8) {
        away_ = std::max(away_, 0) + 1;
    } else if (watch_ && off < -kJumpQ8) {
        away_ = std::min(away_, 0) - 1;
    } else {
        away_ = 0;
    }
    if (away_ >= kLinesUp || away_ <= -kLinesDown) {
        away_ = 0;
        known_low = low;
        fast_[source] = kFastLines;
    }
    const bool fast = fast_[source] > 0;
    if (fast) {
        --fast_[source];
    }
    const int32_t part = fast ? kFastFollow : kFollow;
    known += (median - known) / part;
    if (fast || away_ == 0) {
        known_low += (low - known_low) / part;
    }
}

// The level that a quarter of a block's bins lie below, without what flatten takes out of them: a carrier and the
// harmonics of a voice do not move it far
int32_t Spectrum::quarter_of(size_t block) const {
    const size_t first = block_start(block), end = block_start(block + 1);
    std::array<int32_t, 2 * kBlockBins> levels;
    size_t count = 0;
    for (size_t k = first; k < end && count < levels.size(); ++k) {
        levels[count++] = level_[k] + lift_q8_[k] - add_q8_[k];
    }
    std::nth_element(levels.begin(), levels.begin() + count / 4, levels.begin() + count);
    return levels[count / 4];
}

// One block a line in turn, and on the line after the last one the result is taken over: a few times a second. The
// noise of a block is followed over seconds, down sooner than up, as what is heard only ever adds to it
void Spectrum::track_slope() {
    if (turn_ < blocks_) {
        const int32_t now = quarter_of(turn_);
        int32_t &known = slope_q8_[turn_++];
        const int32_t off = now - known;
        known = slope_known_ ? known + (off >> (off < 0 ? kFlatDown : kFlatUp)) : now;
        return;
    }
    turn_ = 0;
    slope_known_ = true;
    make_flat();
}

// What to take off each bin: how far its block lies above or below the middle one, straight between the middles of the
// blocks. Outside the filter nothing, so that nothing there is raised into view
void Spectrum::make_flat() {
    const size_t last = blocks_ - 1;
    // Each block is the middle one of itself and its neighbours, so that a signal that fills one block does not count.
    // At an end the line through the two inside stands for the neighbour that is not there
    std::array<int32_t, kMaxBlocks> smooth{};
    for (size_t i = 0; i <= last; ++i) {
        const int32_t before = i > 0 ? slope_q8_[i - 1] : 2 * slope_q8_[1] - slope_q8_[2];
        const int32_t after = i < last ? slope_q8_[i + 1] : 2 * slope_q8_[last - 1] - slope_q8_[last - 2];
        const int32_t here = slope_q8_[i];
        smooth[i] = std::max(std::min(before, after), std::min(std::max(before, after), here));
    }
    std::array<int32_t, kMaxBlocks> sorted = smooth;
    std::sort(sorted.begin(), sorted.begin() + blocks_);
    const int32_t middle = (sorted[last / 2] + sorted[blocks_ / 2]) / 2;

    const auto off = [&](size_t i) { return std::clamp(smooth[i] - middle, -kMostFlatQ8, kMostFlatQ8); };
    const auto centre = [&](size_t i) { return (block_start(i) + block_start(i + 1)) / 2; };
    size_t k = band_first_;
    const auto take_out = [&](int32_t value) { add_q8_[k] = static_cast<int16_t>(lift_q8_[k] - value); };
    for (const size_t end = centre(0); k < end; ++k) {
        take_out(off(0));
    }
    for (size_t i = 0; i < last; ++i) {
        const size_t end = centre(i + 1);
        int32_t value = off(i) * 256;
        const int32_t rise = (off(i + 1) * 256 - value) / static_cast<int32_t>(end - centre(i));
        for (; k < end; ++k, value += rise) {
            take_out(value / 256);
        }
    }
    for (; k < band_end_; ++k) {
        take_out(off(last));
    }
}

}  // namespace sound_scope

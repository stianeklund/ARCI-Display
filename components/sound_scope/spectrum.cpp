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
// The classic colors are black this far lower, 4 dB below the median, and white where the blue ones are
constexpr int32_t kClassicDropQ8 = 7 << 8;
constexpr int32_t kLowestQ8 = 20 << 8;   // Digital silence stays black
// Counts of lines are of the usual ones, 60 a second: with the finer bins half as many, which is the same time
constexpr int32_t kFollow = 64;          // Lines: about a second
constexpr int32_t kFastFollow = 6;       // The same while the gain has just changed
// The sound shows a change of gain when what a fifth of the bins lies below is this far from before, for so many lines
// in a row. Speech and keying come back within it sooner
constexpr int32_t kJumpQ8 = 6 << 8;
constexpr int kLinesUp = 60, kLinesDown = 30;
// Averaged: the further a bin is above the noise, now or a line ago, the more the new line counts, from what the
// setting gives up to all of it, on the square of the way, so that there is no step between noise and signal. Higher,
// and a weak signal comes and goes more slowly
constexpr int32_t kSoftFromQ8 = 4 << 8, kSoftSpanQ8 = 10 << 8;  // 4 to 14 dB above the noise
// Flatten
constexpr size_t kLeastBlocks = 4;  // A narrower filter has no slope to speak of
// A pass of learning takes so many lines, so that each cell is looked at 12 times a second however wide the filter is,
// and a pass of taking the noise out so many
constexpr size_t kLearnLines = 5, kApplyLines = 10;
constexpr uint32_t kSeedPasses = 8;      // Of the first two thirds of a second all that is heard counts
constexpr int32_t kLearnLeakQ8 = 40;    // And while learning a level far above raises the noise this much a look
constexpr uint32_t kSettledPasses = 42;  // Three and a half seconds of learning
constexpr uint32_t kMostLooks = 192;     // The mean is of all looks up to so many, then they weigh less and less
// So far below the noise it was too high, and comes down at once by what is beyond. Once settled it takes much more,
// as the noise itself would else do it now and then
constexpr int32_t kFarQ8 = 8 << 8, kSettledFarQ8 = 14 << 8;
constexpr int32_t kSignalQ8 = 6 << 8;      // So far above it is a signal, which hardly moves it
constexpr int32_t kSettledSignalQ8 = 4 << 8;  // Nearer once settled, or a keyed signal would creep in
constexpr int32_t kLoudQ8 = 4 << 8;        // A line whose quiet part is this much louder than lately is not noise
constexpr size_t kRadius = 4;          // Cells: a peak of less than twice this is a signal and not the noise
constexpr int32_t kPeakQ8 = 1 << 8;
constexpr int32_t kMostCutQ8 = 30 << 8, kMostRaiseQ8 = 33 << 8;
// What lies further below the middle holds practically nothing, and is not raised: less and less from the one to the other
constexpr int32_t kNothingFromQ8 = 48 << 8, kNothingQ8 = 60 << 8;
constexpr size_t kSilentSamples = 64;    // Zeros in a row, 5 ms: digital silence, which sound does not have

// Cleaning. How far a bin is above the noise counts up to so much, and nothing below it
constexpr int32_t kMostAboveQ8 = 12 << 8;
constexpr int kLatelyBits = 3;     // More of lately_ than of a level
constexpr int kLatelyShift = 5;    // It goes 1/32 of the way with a line, half a second
constexpr int32_t kStrongQ8 = 7 << 8;  // From here on what is there now passes at once
// The noise of the line goes with that of its low levels, which a radio's AGC moves between words and dots, so far
constexpr int32_t kNoiseDownQ8 = 6 << 8, kNoiseUpQ8 = 12 << 8;
// Below `from` lately, each dB takes 4 dB of the brightness, up to `most`. Noise is at 1 to 2 dB, seldom at 3
struct Cleaning {
    int32_t from, most;
};
constexpr std::array<Cleaning, 3> kCleaning = {{{0, 0}, {3 << 8, 6 << 8}, {4 << 8, 12 << 8}}};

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
    for (size_t i = 0; i < taps_.size(); ++i) {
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
        // The filter is the same from both ends, so one multiplication does for two samples. Four at a time, because
        // this is a large part of the sound's work
        const int16_t *up = work_.data() + i;
        const int16_t *down = up + kTaps - 1;
        int32_t sum = 1 << 14;
        for (size_t k = 0; k < taps_.size(); k += 4, up += 4, down -= 4) {
            sum += taps_[k] * (up[0] + down[0]) + taps_[k + 1] * (up[1] + down[-1]) +
                   taps_[k + 2] * (up[2] + down[-2]) + taps_[k + 3] * (up[3] + down[-3]);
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
    size_t at = 0;
    for (const size_t points : {kFftPoints, kFinePoints}) {
        for (size_t i = 0; i < points; ++i) {
            const float turn = 2 * kPi * i / (points - 1);
            hann_[at++] = static_cast<int16_t>(std::lround(32767.0f * 0.5f * (1 - std::cos(turn))));
        }
    }
    for (size_t i = 0; i < fraction_.size(); ++i) {
        fraction_[i] = static_cast<uint16_t>(std::lround(256.0f * std::log2(1 + (i + 0.5f) / fraction_.size())));
    }
    for (size_t i = 0; i < power_.size(); ++i) {
        power_[i] = std::pow(10.0f, (i + 0.5f) * 0.05f);  // The middle of the half dB
    }
    set_tuning({});
}

void Spectrum::set_scale(int low_hz, int high_hz, bool fine) {
    stands_for_ = fine ? 2 : 1;
    points_ = fine ? kFinePoints : kFftPoints;
    hop_ = fine ? kFineHop : kHop;
    bins_ = fine ? kFineBins : kBins;
    cell_bins_ = kCellBins * stands_for_;
    first_bin_ = low_hz * points_ / kRateHz;
    last_bin_ = std::min<size_t>(bins_ - 1, high_hz * points_ / kRateHz + 1);
    lift_q8_.fill(0);
    if (high_hz - low_hz > kLiftAboveWidthHz) {
        for (size_t k = first_bin_; k <= last_bin_; ++k) {
            const float hz = static_cast<float>(k * kRateHz) / points_;
            if (hz > kLiftFromHz) {
                lift_q8_[k] = static_cast<uint16_t>(std::lround(256 * kLiftDbPerOctave * std::log2(hz / kLiftFromHz)));
            }
        }
    }
    floor_q8_.fill(-1);
    low_q8_.fill(-1);
    fast_.fill(0);
    band_first_ = band_end_ = blocks_ = 0;
    forget_noise();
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
    drop_q8_ = tuning.colors == Colors::Classic ? kClassicDropQ8 : 0;
    const auto per = [](int32_t range) { return static_cast<uint32_t>(((uint64_t{255} << 32) + range - 1) / range); };
    per_range_ = per(range_q8_);
    per_shade_ = per(range_q8_ + drop_q8_);
    averaging_ = tuning.averaging;
    // Of received sound only, as flatten: what the microphone hears is not the noise that this is about
    const size_t cleaning = source_ == Source::Radio ? std::min<size_t>(tuning.cleaning, kCleaning.size() - 1) : 0;
    if (cleaning_ == 0 && cleaning > 0) {
        lately_.fill(0);  // Not followed while off
        sum_noise_ = int64_t{floor_q8_[static_cast<size_t>(source_)]} * summed_;  // For the rest of a long row
    }
    cleaning_ = cleaning;
    watch_ = !look.transmit;
    if (tuning.speed == Speed::Long && !summing_) {
        clear_sums();
    }
    summing_ = tuning.speed == Speed::Long;

    size_t first = 0, end = 0;
    if (look.passband_low_hz >= 0 && look.passband_high_hz > look.passband_low_hz) {
        // With the bins at the edges, which the pixels there are drawn from
        first = std::max<size_t>(first_bin_, look.passband_low_hz * points_ / kRateHz);
        end = std::min<size_t>(last_bin_, (look.passband_high_hz * points_ + kRateHz - 1) / kRateHz) + 1;
        end = std::max(end, first);
    }
    if (first != band_first_ || end != band_end_) {
        band_first_ = first;
        band_end_ = end;
        const size_t blocks = std::min((end - first) / (kBlockCells * cell_bins_), kMaxBlocks);
        blocks_ = blocks >= kLeastBlocks ? blocks : 0;
        forget_noise();
    }
    if (!tuning.flatten) {
        forget_noise();  // Switched on again it learns anew
    }
    // Received sound only. What was learned is kept over a transmission
    const bool was = flatten_;
    flatten_ = tuning.flatten && !look.transmit && source_ == Source::Radio && blocks_ > 0;
    if (!flatten_) {
        std::copy(lift_q8_.begin(), lift_q8_.end(), add_q8_.begin());
    } else if (!was && middle_known_) {
        for (size_t from = first_cell(); from < end_cell(); from += apply_chunk()) {
            take_out(from, std::min(end_cell(), from + apply_chunk()), false);
        }
    }
}

void Spectrum::forget_noise() {
    std::copy(lift_q8_.begin(), lift_q8_.end(), add_q8_.begin());
    block_sum_.fill(0);
    passes_ = 0;
    learn_at_ = apply_at_ = 0;
    quiet_q8_ = -1;
    middle_known_ = false;
}

void Spectrum::restart() {
    decimator_.restart();
    samples_.fill(0);
    line_.fill(0);
    shade_.fill(0);
    chunk_count_ = 0;
    chunk_next_ = 0;
    next_ = 0;
    fresh_ = 0;
    silent_ = 0;
    unbroken_ = 0;
    was_whole_ = false;
    away_ = 0;
    lately_.fill(0);
    clear_sums();
}

void Spectrum::clear_sums() {
    sum_.fill(0);
    summed_ = 0;
    sum_noise_ = 0;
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

// A line is due every hop_ samples at 12 kHz, made of the last points_
bool Spectrum::push(int16_t sample) {
    samples_[next_] = sample;
    next_ = (next_ + 1) & (points_ - 1);
    silent_ = sample == 0 ? silent_ + 1 : 0;
    unbroken_ = silent_ >= kSilentSamples ? 0 : std::min(unbroken_ + 1, points_);
    if (++fresh_ < hop_) {
        return false;
    }
    fresh_ = 0;
    return true;
}

// The windowed samples, shifted up as far as they go below 16384: the FFT only ever scales down, so weak sound
// would lose its low bits. Returns the data's exponent, and in offset the sum of the windowed samples, not rounded
int Spectrum::fill_fft(int32_t &offset) const {
    const size_t points = points_;
    const int16_t *window = hann_.data() + (points == kFftPoints ? 0 : kFftPoints);
    int16_t *out = fft_;
    int32_t low = 0, high = 0;
    int32_t whole = 0, parts = 0;  // Of the sum, the second in 1/32768
    const auto take = [&](const int16_t *samples, size_t count) {
        for (const int16_t *const end = samples + count; samples != end; ++samples, ++window, ++out) {
            const int32_t product = *samples * *window;
            const int32_t value = product >> 15;
            whole += value;
            parts += product & 0x7fff;
            *out = static_cast<int16_t>(value);
            low = std::min(low, value);
            high = std::max(high, value);
        }
    };
    // From the oldest, which is the next one to be replaced, round to the newest
    take(samples_.data() + next_, points - next_);
    take(samples_.data(), next_);
    offset = whole + (parts >> 15);
    const uint32_t peak = std::max(high, -low);
    const int shift = peak == 0 ? 0 : std::max(0, std::countl_zero(peak) - 18);
    if (shift > 0) {
        for (size_t i = 0; i < points; ++i) {
            fft_[i] = static_cast<int16_t>(fft_[i] * (1 << shift));
        }
    }
    return -shift;
}

// 0 Hz holds no sound, only what is off from zero: the rounding down of the window's product, and what the radio
// itself may be off. Flatten lifts where little is and would make a bright line of it. A Hann window puts what the
// radio is off half into 1 bin up too, negative: that is taken out there, and 0 Hz shows what 1 bin up does
void Spectrum::take_out_offset(int32_t offset, int exponent) {
    const int32_t half = (exponent >= 0 ? offset >> exponent : offset << -exponent) / 2;
    fft_[2] = saturate16(fft_[2] + half);
    fft_[0] = fft_[2];
    fft_[1] = fft_[3];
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

// The power of each bin as a level, with lift and flatten, and the histogram of them for the noise. Summed: the power
// of that level goes into the sum of the row. Averaged: each
// level moves 1 / 2^weight of the way to the new one, rounded, so that it does not settle below it, and the further
// above the noise the more, up to all of it: the noise is calmed, and a signal is as bright as without. A line of the
// finer bins comes half as often, so it goes as far as two would
template <bool kAveraged, bool kSummed>
void Spectrum::take_levels(int exponent, int weight, std::array<uint16_t, kSteps> &count) {
    const int32_t rest = 256 - (256 >> weight);
    const int32_t least = stands_for_ == 1 ? 256 - rest : 256 - ((rest * rest) >> 8);  // Of the new line, in 1/256
    const int32_t from = floor_q8_[static_cast<size_t>(source_)] + kSoftFromQ8;
    for (size_t k = first_bin_; k <= last_bin_; ++k) {
        int32_t level = level_q8(fft_[2 * k], fft_[2 * k + 1], exponent);
        level = level > 0 ? std::max<int32_t>(level + add_q8_[k], 0) : 0;
        if constexpr (kSummed) {
            sum_[k] += power_[std::min<size_t>(level >> 7, kPowers - 1)];
        }
        if constexpr (kAveraged) {
            const int32_t last = level_[k];
            const int32_t over = std::clamp<int32_t>(std::max(level, last) - from, 0, kSoftSpanQ8);
            const uint32_t way = static_cast<uint32_t>(over) / (kSoftSpanQ8 >> 8);  // 256: all the way
            const int32_t by = least + static_cast<int32_t>((static_cast<uint32_t>(256 - least) * way * way) >> 16);
            level = last + (((level - last) * by + 128) >> 8);
        }
        level_[k] = static_cast<uint16_t>(level);
        ++count[std::min<int32_t>(level >> 8, kSteps - 1)];
    }
}

void Spectrum::make_line() {
    int32_t offset;
    const int exponent = transform_(context_, fft_, points_, fill_fft(offset));
    take_out_offset(offset, exponent);
    // Only a window that holds sound all through tells the noise: else digital silence, before PTT opens the
    // microphone, would be taken for it, and the room after it painted white
    const bool whole = unbroken_ == points_;
    // Averaging starts from a line that holds sound, which stands as it is
    const int weight = whole && was_whole_ ? averaging_ : 0;
    was_whole_ = whole;

    // A window of half silence or more would make the row's mean darker than its sound was
    const bool summed = summing_ && unbroken_ >= points_ / 2;
    summed_ += summed;
    std::array<uint16_t, kSteps> count{};
    if (weight > 0) {
        summed ? take_levels<true, true>(exponent, weight, count) : take_levels<true, false>(exponent, weight, count);
    } else {
        summed ? take_levels<false, true>(exponent, 0, count) : take_levels<false, false>(exponent, 0, count);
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
    const int32_t median = level_of(step), low = level_of(low_step < 0 ? step : low_step);
    if (whole) {
        follow_noise(median, low);
        if (flatten_) {
            learn_noise();
            for (int part = 0; part < stands_for_; ++part) {
                apply_part();  // What it takes out counts from the next line on
            }
        }
    }
    const int32_t known = floor_q8_[static_cast<size_t>(source_)];
    black_q8_ = (known < 0 ? median : known) + kMarginQ8 - gain_q8_;
    draw_levels(black_q8_, range_q8_, per_range_, line_);
    if (cleaning_ > 0) {
        const int32_t moved = known < 0 ? 0 : low - low_q8_[static_cast<size_t>(source_)];
        const int32_t noise = (known < 0 ? median : known) + std::clamp(moved, -kNoiseDownQ8, kNoiseUpQ8);
        const auto level_at = [levels = level_.data()](size_t k) { return static_cast<int32_t>(levels[k]); };
        if (summing_) {  // take_mean() draws
            sum_noise_ += summed ? noise : 0;
            clean<true, false>(noise, 0, level_at, shade_);
        } else {
            clean<true, true>(noise, black_q8_ - drop_q8_, level_at, shade_);
        }
    } else if (drop_q8_ > 0) {
        draw_levels(black_q8_ - drop_q8_, range_q8_ + drop_q8_, per_shade_, shade_);
    }
}

// What stays or comes again at a frequency, as a tone, keying and the traces of FT8 do, is above the noise in the mean
// of the last half second, and a speck of the noise is not: so that mean tells how much of a bin is taken off. It is of
// the bin with its two neighbors, which hold what the window spreads. What is strong now passes at once. kLearn: the
// levels go into that mean. kDraw: they are drawn, less what is taken off
template <bool kLearn, bool kDraw, class LevelOf>
void Spectrum::clean(int32_t noise, int32_t black, const LevelOf &level_of, Line &line) {
    const auto [from, most] = kCleaning[cleaning_];
    const int shift = kLatelyShift - (stands_for_ - 1);  // The same time with the finer bins
    const int32_t range = range_q8_ + drop_q8_;
    const uint32_t per_range = per_shade_;
    const size_t last = last_bin_;
    uint16_t *const lately = lately_.data();
    const auto above_noise = [noise](int32_t level) { return std::clamp<int32_t>(level - noise, 0, kMostAboveQ8); };
    int32_t level = level_of(first_bin_);
    int32_t here = above_noise(level), before = here;  // Past the ends it goes on as it is there
    for (size_t k = first_bin_; k <= last; ++k) {
        const int32_t next = k < last ? level_of(k + 1) : level;
        const int32_t after = above_noise(next);
        const int32_t now = (before + 2 * here + after) >> 2;
        int32_t mean = lately[k];
        if constexpr (kLearn) {
            mean += ((now << kLatelyBits) - mean) >> shift;
            lately[k] = static_cast<uint16_t>(mean);
        }
        if constexpr (kDraw) {
            const int32_t held = (mean >> kLatelyBits) + 2 * std::max<int32_t>(now - kStrongQ8, 0);
            const int32_t off = std::clamp<int32_t>((from - held) * 4, 0, most);
            const int32_t above = std::clamp<int32_t>(level - off - black, 0, range);
            line[k] = static_cast<uint8_t>((uint64_t{static_cast<uint32_t>(above)} * per_range) >> 32);
        }
        before = here;
        here = after;
        level = next;
    }
}

// The log of the sum from its bits as a float, as log2_q8() takes that of an integer
[[gnu::always_inline]] inline int32_t Spectrum::level_of_mean(float mean) const {
    const auto bits = std::bit_cast<uint32_t>(mean);
    const int32_t log2 = ((static_cast<int32_t>(bits >> 23) - 127) << 8) + fraction_[bits >> 17 & 63];
    return log2 * kDbPerOctaveQ8 / 256;
}

void Spectrum::take_mean(Line &row) {
    const size_t last = last_bin_;
    if (summed_ == 0) {
        std::fill(row.begin() + first_bin_, row.begin() + last + 1, 0);
        return;
    }
    const float share = 1.0f / summed_;
    const int32_t black = black_q8_ - drop_q8_, range = range_q8_ + drop_q8_;
    if (cleaning_ > 0) {
        const auto level_at = [this, share](size_t k) { return level_of_mean(sum_[k] * share); };
        clean<false, true>(static_cast<int32_t>(sum_noise_ / summed_), black, level_at, row);
        clear_sums();
        return;
    }
    for (size_t k = first_bin_; k <= last; ++k) {
        const int32_t above = std::clamp<int32_t>(level_of_mean(sum_[k] * share) - black, 0, range);
        row[k] = static_cast<uint8_t>((uint64_t{static_cast<uint32_t>(above)} * per_shade_) >> 32);
    }
    clear_sums();
}

// The levels of the bins as brightness, from black to range above it
void Spectrum::draw_levels(int32_t black, int32_t range, uint32_t per_range, Line &line) const {
    const size_t last = last_bin_;  // Held here, or each byte written would have it read again
    for (size_t k = first_bin_; k <= last; ++k) {
        const int32_t above = std::clamp<int32_t>(level_[k] - black, 0, range);
        line[k] = static_cast<uint8_t>((uint64_t{static_cast<uint32_t>(above)} * per_range) >> 32);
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
    if (away_ >= kLinesUp / stands_for_ || away_ <= -kLinesDown / stands_for_) {
        away_ = 0;
        known_low = low;
        fast_[source] = static_cast<uint8_t>(kFastLines / stands_for_);
    }
    const bool fast = fast_[source] > 0;
    if (fast) {
        --fast_[source];
    }
    const int32_t part = (fast ? kFastFollow : kFollow) / stands_for_;
    known += (median - known) / part;
    if (fast || away_ == 0) {
        known_low += (low - known_low) / part;
    }
}

// The level that an eighth of the bins in the filter lie below, as they were heard, from one in every 47 Hz. The
// ends of a filter and the gaps beside its signals make it up, so it goes with the gain and not with what is heard
int32_t Spectrum::quiet_of_line() const {
    std::array<uint8_t, kSteps / 2> count{};  // Of 2 dB each
    int total = 0;
    for (size_t k = band_first_; k < band_end_; k += 2 * cell_bins_, ++total) {
        const int32_t level = level_[k] == 0 ? 0 : level_[k] + lift_q8_[k] - add_q8_[k];
        ++count[std::clamp<int32_t>(level >> 9, 0, kSteps / 2 - 1)];
    }
    int seen = 0, step = 0, low = -1;
    for (; step < kSteps / 2 - 1; ++step) {
        seen += count[step];
        if (low < 0 && seen > total / 8) {
            low = step;
        }
        if (seen > total / 2) {
            break;
        }
    }
    low = low < 0 ? step : low;
    // Where much of the filter holds nothing, that is not the quiet of the sound
    return std::max<int32_t>((low << 9) + 256, (step << 9) + 256 - kMostCutQ8);
}

// Of a cell, what was heard: without what flatten takes out
int32_t Spectrum::heard_q8(size_t cell, int32_t quiet) const {
    int32_t sum = 0, bins = 0;
    for (size_t k = std::max(cell * cell_bins_, band_first_); k < std::min((cell + 1) * cell_bins_, band_end_); ++k) {
        sum += level_[k] == 0 ? quiet - kNothingQ8 : level_[k] + lift_q8_[k] - add_q8_[k];
        ++bins;
    }
    if (bins == static_cast<int32_t>(cell_bins_)) {
        return sum >> (std::bit_width(cell_bins_) - 1);
    }
    return bins > 1 ? sum / bins : sum;
}

// A part of the cells, or with the finer bins two, so that each is looked at as often. The noise of a cell is the mean
// of what it shows near the noise, which is a running mean at first, to be there in seconds, and then a very slow one.
// What lies far above is a signal and hardly moves it, and where the level stays far below for a moment, a signal was
// taken for it. All against the quiet of the line, so that a change of gain is not one of the noise
void Spectrum::learn_noise() {
    const int32_t quiet = quiet_of_line();
    // Of one line it jumps about, so it is told against its mean lately, which is quicker down than up
    const int shift = (quiet < quiet_q8_ ? 6 : 9) - stands_for_;
    quiet_q8_ = quiet_q8_ < 0 ? quiet : quiet_q8_ + ((quiet - quiet_q8_) >> shift);
    if (passes_ >= kSettledPasses && quiet > quiet_q8_ + kLoudQ8) {
        return;  // Signals over all of the filter
    }
    for (int part = 0; part < stands_for_; ++part) {
        learn_part(quiet);
    }
}

void Spectrum::learn_part(int32_t quiet) {
    const bool settled = passes_ >= kSettledPasses;
    const int32_t share = (1 << 16) / static_cast<int32_t>(std::min(passes_ + 1, kMostLooks));  // Of a look, in 2^-16
    const int32_t far = settled ? kSettledFarQ8 : kFarQ8;
    const int32_t near = settled ? kSettledSignalQ8 : kSignalQ8;
    const size_t chunk = (end_cell() - first_cell() + kLearnLines - 1) / kLearnLines;
    const size_t from = first_cell() + learn_at_ * chunk;
    for (size_t j = from; j < std::min(end_cell(), from + chunk); ++j) {
        const int32_t now = std::clamp<int32_t>(heard_q8(j, quiet) - quiet, INT16_MIN / 2, INT16_MAX / 2);
        int32_t smooth = now, noise = now;
        if (passes_ > 0) {
            smooth = (smooth_q8_[j] + now) >> 1;
            noise = noise_q8_[j];
            // Twice in a row, as one line of noise alone dips far enough now and then
            const int32_t least_below = std::max<int32_t>(smooth, smooth_q8_[j]);
            if (least_below - noise < -far) {
                noise = least_below + far;
            } else if (passes_ < kSeedPasses || now - noise < near) {
                // Once settled, what lies as far below counts for little, as much above does not count: else it would
                // creep down, and away from the cells under signals
                const int32_t by = settled && now - noise < -near ? share >> 2 : share;
                noise += ((now - noise) * by + (1 << 15)) >> 16;
            } else {
                noise += settled ? (passes_ & 3) == 0 : kLearnLeakQ8;
            }
        }
        smooth_q8_[j] = saturate16(smooth);
        noise_q8_[j] = saturate16(noise);
    }
    if (++learn_at_ == kLearnLines) {
        learn_at_ = 0;
        ++passes_;
    }
}

size_t Spectrum::apply_chunk() const {
    return (end_cell() - first_cell() + kApplyLines - 1) / kApplyLines;
}

void Spectrum::apply_part() {
    if (passes_ == 0) {
        return;
    }
    if (apply_at_ == kApplyLines) {  // A line of its own, so that none has much to do
        apply_at_ = 0;
        find_middle();
        return;
    }
    const size_t from = first_cell() + apply_at_++ * apply_chunk();
    if (from < end_cell()) {
        take_out(from, std::min(end_cell(), from + apply_chunk()), true);
    }
}

// The noise of the cells from `from` to `to`, at most a chunk of apply_part(), is taken off their bins. A peak that is
// narrower than a filter's slope or bump is left out, so that a carrier or a tone stays as strong. Then straight from
// cell to cell. With `sum`, the cells count for the middle
void Spectrum::take_out(size_t from, size_t to, bool sum) {
    constexpr size_t kMost = (kCells + kApplyLines - 1) / kApplyLines;
    constexpr size_t kWindow = 2 * kRadius + 1;
    static_assert(kWindow == 9);  // What slide() makes
    const int first = static_cast<int>(first_cell()), last = static_cast<int>(end_cell()) - 1;
    const size_t cells = to - from;
    const bool fine = cell_bins_ != kCellBins;
    // For the cells from - 2 to to + 1, of which the outer ones are only for the smoothing
    const int start = static_cast<int>(from) - 2;
    std::array<int16_t, kMost + 4 + 4 * kRadius> work;
    size_t count = cells + 4 + 4 * kRadius;
    // Outside the filter is nothing: the fall of an end stays, and a carrier at an end is a peak like any other
    for (size_t i = 0; i < count; ++i) {
        const int j = start - static_cast<int>(2 * kRadius) + static_cast<int>(i);
        work[i] = j >= first && j <= last ? noise_q8_[j] : INT16_MIN;
    }
    // Each becomes the least or the most of the kWindow from it on
    const auto slide = [&work, &count](auto pick) {
        for (const size_t by : {1, 2, 4, 1}) {
            count -= by;
            for (size_t i = 0; i < count; ++i) {
                work[i] = pick(work[i], work[i + by]);
            }
        }
    };
    slide([](int16_t a, int16_t b) { return std::min(a, b); });
    slide([](int16_t a, int16_t b) { return std::max(a, b); });

    std::array<int32_t, kMost + 4> clipped;
    for (size_t i = 0; i < cells + 4; ++i) {
        const int32_t noise = noise_q8_[std::clamp(start + static_cast<int>(i), first, last)];
        clipped[i] = noise > work[i] + kPeakQ8 ? work[i] : noise;
    }
    std::array<int32_t, kMost + 2> shape;  // Of the cells from - 1 to to
    for (size_t i = 0; i < cells + 2; ++i) {
        const int j = start + 1 + static_cast<int>(i);
        // Not at the ends, where a slope would be bent
        shape[i] = j > first && j < last ? (clipped[i] + 2 * clipped[i + 1] + clipped[i + 2]) >> 2 : clipped[i + 1];
    }

    const auto take = [this](size_t bin, int32_t noise) {
        if (bin < band_first_ || bin >= band_end_) {
            return;
        }
        const int32_t value = noise - middle_q8_;
        int32_t raise = -value;
        if (raise > kNothingFromQ8) {
            raise = std::max<int32_t>(kMostRaiseQ8 - 6 * (raise - kNothingFromQ8), 0);
        }
        add_q8_[bin] = static_cast<int16_t>(lift_q8_[bin] - std::clamp(value, -std::min(raise, kMostRaiseQ8), kMostCutQ8));
    };
    for (size_t j = from, i = 1; j < to; ++j, ++i) {
        const int at = static_cast<int>(j);
        const int32_t here = shape[i];
        // Past the ends the slope goes on
        const int32_t before = at > first ? shape[i - 1] : 2 * here - shape[i + 1];
        const int32_t after = at < last ? shape[i + 1] : 2 * here - shape[i - 1];
        if (sum) {
            block_sum_[std::min((j - first_cell()) / kBlockCells, blocks_ - 1)] += here;
        }
        if (middle_known_ && !fine) {
            take(j * 2, (3 * here + before) >> 2);
            take(j * 2 + 1, (3 * here + after) >> 2);
        } else if (middle_known_) {
            take(j * 4, (5 * here + 3 * before) >> 3);
            take(j * 4 + 1, (7 * here + before) >> 3);
            take(j * 4 + 2, (7 * here + after) >> 3);
            take(j * 4 + 3, (5 * here + 3 * after) >> 3);
        }
    }
}

// Each block of cells has its mean, and the middle one of those stays as bright as it is
void Spectrum::find_middle() {
    std::array<int32_t, kMaxBlocks> means{};
    for (size_t i = 0; i < blocks_; ++i) {
        const size_t cells = i + 1 < blocks_ ? kBlockCells : end_cell() - first_cell() - i * kBlockCells;
        means[i] = block_sum_[i] / static_cast<int32_t>(cells);
    }
    block_sum_.fill(0);
    std::nth_element(means.begin(), means.begin() + blocks_ / 2, means.begin() + blocks_);
    middle_q8_ = means[blocks_ / 2];
    middle_known_ = true;
}

}  // namespace sound_scope

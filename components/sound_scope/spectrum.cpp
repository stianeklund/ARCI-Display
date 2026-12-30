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
constexpr int32_t kSteps = 192;          // dB: a full-scale sine is 138, and the lift comes on top
constexpr int32_t kMarginQ8 = 3 << 8;    // dB above the median of the noise it is still black
constexpr int32_t kRangeQ8 = 48 << 8;    // dB from black to white
constexpr int32_t kLowestQ8 = 20 << 8;   // Digital silence stays black
constexpr int32_t kFollow = 32;          // Lines: about a second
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
    restart();
}

void Spectrum::set_source(Source source) {
    source_ = source;
    restart();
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
        const size_t count = std::min<size_t>(in.size(), kDecimation * chunk_out_.size());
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
uint32_t Spectrum::log2_q8(uint32_t value) const {
    const int top = std::bit_width(value) - 1;
    const uint32_t six = top >= 6 ? value >> (top - 6) : value << (6 - top);
    return (static_cast<uint32_t>(top) << 8) + fraction_[six & 63];
}

// Power of re + j im times 2^exponent, in dB / 256. 0 for none
int32_t Spectrum::level_q8(int32_t re, int32_t im, int exponent) const {
    const uint32_t power = static_cast<uint32_t>(re * re) + static_cast<uint32_t>(im * im);
    if (power == 0) {
        return 0;
    }
    return ((static_cast<int32_t>(log2_q8(power)) + exponent * 512) * kDbPerOctaveQ8) / 256;
}

void Spectrum::make_line() {
    const int exponent = transform_(context_, fft_, fill_fft());

    std::array<uint16_t, kSteps> count{};
    for (size_t k = first_bin_; k <= last_bin_; ++k) {
        const int32_t level = k == 0 ? level_q8(fft_[0], 0, exponent) : level_q8(fft_[2 * k], fft_[2 * k + 1], exponent);
        level_[k] = level > 0 ? level + lift_q8_[k] : level;
        ++count[std::clamp<int32_t>(level_[k] >> 8, 0, kSteps - 1)];
    }

    // The noise is the median of the bins in view, followed slowly
    size_t seen = 0;
    int32_t step = 0;
    for (; step < kSteps - 1; ++step) {
        seen += count[step];
        if (seen > (last_bin_ - first_bin_) / 2) {
            break;
        }
    }
    const int32_t median = std::max<int32_t>((step << 8) + 128, kLowestQ8);
    // Only a window that holds sound all through tells the noise: else digital silence, before PTT opens the
    // microphone, would be taken for it, and the room after it painted white
    int32_t &known = floor_q8_[static_cast<size_t>(source_)];
    const bool whole = unbroken_ == kFftPoints;
    if (whole) {
        known = known < 0 ? median : known + (median - known) / kFollow;
    }
    const int32_t black = (known < 0 ? median : known) + kMarginQ8;
    for (size_t k = first_bin_; k <= last_bin_; ++k) {
        line_[k] = static_cast<uint8_t>(std::clamp<int32_t>(level_[k] - black, 0, kRangeQ8) * 255 / kRangeQ8);
    }
}

}  // namespace sound_scope

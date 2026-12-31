// The filters between the codec's 48 kHz and the rates of OpenRRC's codings
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "rate_converter.h"
#include "unity.h"

using rrc::Downsampler;
using rrc::RateFilters;
using rrc::Upsampler;

void setUp() {}
void tearDown() {}

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr uint32_t kHighRate = 48000;
constexpr double kAmplitude = 16000;
constexpr unsigned kFactors[] = {2, 3, 4, 6};  // 24, 16, 12 and 8 kHz
constexpr double kSuppressionDb = 55;

const RateFilters filters;

std::vector<int16_t> sine(double hz, uint32_t rate, size_t count) {
    std::vector<int16_t> out(count);
    for (size_t i = 0; i < count; ++i) {
        out[i] = static_cast<int16_t>(std::lround(kAmplitude * std::sin(2 * kPi * hz * i / rate)));
    }
    return out;
}

std::vector<int16_t> up(unsigned factor, const std::vector<int16_t> &in) {
    Upsampler converter(filters, factor);
    std::vector<int16_t> out(in.size() * factor);
    converter.process(in, out);
    return out;
}

std::vector<int16_t> down(unsigned factor, const std::vector<int16_t> &in) {
    Downsampler converter(filters, factor);
    std::vector<int16_t> out(in.size() / factor);
    converter.process(in, out);
    return out;
}

// 100 ms after the filter has filled, which is a whole number of periods of every multiple of 10 Hz
struct Fit {
    double amplitude;
    double residual;  // RMS of everything that is not the tone
};

Fit fit(const std::vector<int16_t> &sound, double hz, uint32_t rate) {
    const size_t skip = rate / 50, count = rate / 10;
    TEST_ASSERT_GREATER_OR_EQUAL(skip + count, sound.size());
    double sin_sum = 0, cos_sum = 0;
    for (size_t i = 0; i < count; ++i) {
        const double angle = 2 * kPi * hz * i / rate;
        sin_sum += sound[skip + i] * std::sin(angle);
        cos_sum += sound[skip + i] * std::cos(angle);
    }
    const double a = 2 * sin_sum / count, b = 2 * cos_sum / count;
    double rest = 0;
    for (size_t i = 0; i < count; ++i) {
        const double angle = 2 * kPi * hz * i / rate;
        const double error = sound[skip + i] - a * std::sin(angle) - b * std::cos(angle);
        rest += error * error;
    }
    return {std::hypot(a, b), std::sqrt(rest / count)};
}

double db(double ratio) {
    return 20 * std::log10(std::max(ratio, 1e-9));
}

double rms(const std::vector<int16_t> &sound, size_t skip) {
    double sum = 0;
    for (size_t i = skip; i < sound.size(); ++i) {
        sum += static_cast<double>(sound[i]) * sound[i];
    }
    return std::sqrt(sum / static_cast<double>(sound.size() - skip));
}

// Up to 0.4 of the coding's rate: 3.2 kHz at 8 kHz
void passband_is_flat_and_has_no_gain() {
    for (const unsigned factor : kFactors) {
        const uint32_t rate = kHighRate / factor;
        double worst_up = 0, worst_down = 0;
        for (double hz = 100; hz <= 0.4 * rate; hz += 100) {
            const Fit upward = fit(up(factor, sine(hz, rate, rate / 5)), hz, kHighRate);
            const Fit downward = fit(down(factor, sine(hz, kHighRate, kHighRate / 5)), hz, rate);
            worst_up = std::max(worst_up, std::abs(db(upward.amplitude / kAmplitude)));
            worst_down = std::max(worst_down, std::abs(db(downward.amplitude / kAmplitude)));
        }
        printf("factor %u: passband within %.3f dB up, %.3f dB down\n", factor, worst_up, worst_down);
        TEST_ASSERT_TRUE(worst_up < 0.1);
        TEST_ASSERT_TRUE(worst_down < 0.1);
    }
}

// Everything in the output besides the tone: images, and the ripple between the phases of the filter
void going_up_makes_no_images() {
    for (const unsigned factor : kFactors) {
        const uint32_t rate = kHighRate / factor;
        double worst = 200;
        for (double hz = 100; hz <= 0.4 * rate; hz += 100) {
            const Fit upward = fit(up(factor, sine(hz, rate, rate / 5)), hz, kHighRate);
            worst = std::min(worst, -db(upward.residual * std::sqrt(2.0) / upward.amplitude));
        }
        printf("factor %u: images %.1f dB down\n", factor, worst);
        TEST_ASSERT_TRUE(worst > kSuppressionDb);
    }
}

// From 0.6 of the coding's rate on, a tone would fold down into the passband
void going_down_folds_nothing_into_the_passband() {
    for (const unsigned factor : kFactors) {
        const uint32_t rate = kHighRate / factor;
        double worst = 200;
        for (double hz = 0.6 * rate; hz < kHighRate / 2; hz += 130) {
            const std::vector<int16_t> out = down(factor, sine(hz, kHighRate, kHighRate / 5));
            worst = std::min(worst, -db(rms(out, rate / 50) * std::sqrt(2.0) / kAmplitude));
        }
        printf("factor %u: aliases %.1f dB down\n", factor, worst);
        TEST_ASSERT_TRUE(worst > kSuppressionDb);
    }
}

void blocks_of_any_size_give_the_same_sound() {
    for (const unsigned factor : kFactors) {
        const uint32_t rate = kHighRate / factor;
        const std::vector<int16_t> low = sine(700, rate, 4800), high = sine(700, kHighRate, 4800 * factor);
        const std::vector<int16_t> up_once = up(factor, low), down_once = down(factor, high);

        Upsampler upsampler(filters, factor);
        Downsampler downsampler(filters, factor);
        std::vector<int16_t> up_pieces(up_once.size()), down_pieces(down_once.size());
        for (size_t at = 0, size = 1; at < low.size(); size = size % 61 + 1) {
            const size_t n = std::min(size, low.size() - at);
            upsampler.process(std::span(low).subspan(at, n), std::span(up_pieces).subspan(at * factor, n * factor));
            downsampler.process(std::span(high).subspan(at * factor, n * factor),
                                std::span(down_pieces).subspan(at, n));
            at += n;
        }
        TEST_ASSERT_EQUAL_INT16_ARRAY(up_once.data(), up_pieces.data(), up_once.size());
        TEST_ASSERT_EQUAL_INT16_ARRAY(down_once.data(), down_pieces.data(), down_once.size());
    }
}

// A level that stays stays, also when the rate changes under it
void a_change_of_the_factor_makes_no_step() {
    Upsampler upsampler(filters, 6);
    Downsampler downsampler(filters, 6);
    std::array<int16_t, 48> low, high_out;
    std::array<int16_t, 48 * 6> high, up_out;
    low.fill(10000);
    high.fill(10000);
    upsampler.process(low, std::span(up_out).first(48 * 6));
    downsampler.process(high, std::span(high_out).first(48));
    for (const unsigned factor : {3u, 2u, 4u, 6u}) {
        upsampler.set_factor(factor);
        downsampler.set_factor(factor);
        upsampler.process(low, std::span(up_out).first(48 * factor));
        downsampler.process(std::span(high).first(24 * factor), std::span(high_out).first(24));
        for (size_t i = 0; i < 48 * factor; ++i) {
            TEST_ASSERT_INT16_WITHIN(20, 10000, up_out[i]);
        }
        for (size_t i = 0; i < 24; ++i) {
            TEST_ASSERT_INT16_WITHIN(20, 10000, high_out[i]);
        }
    }
}

void a_reset_forgets_the_sound_before() {
    Downsampler downsampler(filters, 3);
    std::array<int16_t, 96> loud, silence{};
    std::array<int16_t, 32> out;
    loud.fill(20000);
    downsampler.process(loud, out);
    downsampler.reset();
    downsampler.process(silence, out);
    for (const int16_t sample : out) {
        TEST_ASSERT_EQUAL_INT16(0, sample);
    }
}

// The filter overshoots at a step: at full scale that must stop at the limit, not wrap around
void full_scale_is_limited() {
    for (const unsigned factor : kFactors) {
        std::vector<int16_t> square(960);
        for (size_t i = 0; i < square.size(); ++i) {
            square[i] = i / 48 % 2 == 0 ? INT16_MAX : INT16_MIN;
        }
        const std::vector<int16_t> out = up(factor, square);
        const size_t delay = (factor * RateFilters::kTapsPerPhase - 1) / 2;
        for (size_t i = 0; i + 48 < square.size(); ++i) {
            if (i % 48 > 8 && i % 48 < 40) {
                const int16_t sample = out[i * factor + delay];
                TEST_ASSERT_TRUE(square[i] > 0 ? sample > 30000 : sample < -30000);
            }
        }
    }
}

// The most that can come in: full scale, each sample with the sign of the tap it meets in one phase. The output must
// stop at that rail, not wrap around to the other
void the_worst_input_saturates_at_its_own_rail() {
    constexpr size_t kTaps = RateFilters::kTapsPerPhase;
    for (const unsigned factor : kFactors) {
        const std::span<const int16_t> coefficients = filters.coefficients(factor);
        for (unsigned phase = 0; phase < factor; ++phase) {
            for (const bool positive : {true, false}) {
                std::vector<int16_t> in(kTaps);  // From the oldest sample on
                for (size_t k = 0; k < kTaps; ++k) {
                    const bool above = coefficients[(kTaps - 1 - k) * factor + phase] >= 0;
                    in[k] = above == positive ? INT16_MAX : INT16_MIN;
                }
                const int16_t sample = up(factor, in)[(kTaps - 1) * factor + phase];
                char message[64];
                std::snprintf(message, sizeof message, "factor %u, phase %u, %s", factor, phase,
                              positive ? "positive" : "negative");
                TEST_ASSERT_EQUAL_INT16_MESSAGE(positive ? INT16_MAX : INT16_MIN, sample, message);
            }
        }
    }
}

// So the sums of products fit in 32 bits: the magnitudes of a phase add up to less than 1, of a filter to less than 2
void a_sum_of_products_cannot_overflow() {
    for (const unsigned factor : kFactors) {
        const std::span<const int16_t> coefficients = filters.coefficients(factor);
        int32_t whole = 0;
        for (unsigned phase = 0; phase < factor; ++phase) {
            int32_t sum = 0;
            for (size_t i = phase; i < coefficients.size(); i += factor) {
                sum += std::abs(coefficients[i]);
            }
            TEST_ASSERT_LESS_THAN_INT32(32768, sum);
            whole += sum;
        }
        TEST_ASSERT_LESS_THAN_INT32(65535, whole);
    }
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(passband_is_flat_and_has_no_gain);
    RUN_TEST(going_up_makes_no_images);
    RUN_TEST(going_down_folds_nothing_into_the_passband);
    RUN_TEST(blocks_of_any_size_give_the_same_sound);
    RUN_TEST(a_change_of_the_factor_makes_no_step);
    RUN_TEST(a_reset_forgets_the_sound_before);
    RUN_TEST(full_scale_is_limited);
    RUN_TEST(the_worst_input_saturates_at_its_own_rail);
    RUN_TEST(a_sum_of_products_cannot_overflow);
    return UNITY_END();
}

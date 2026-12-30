// The spectrum on its own: its settings, how it takes the noise, what flatten and averaging do to noise and signals,
// and how soon it is right after a change of gain.
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

#include "old_lines.h"
#include "pc_fft.h"
#include "spectrum.h"
#include "unity.h"

using namespace sound_scope;

void setUp() {}
void tearDown() {}

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kBinHz = static_cast<double>(kRateHz) / kFftPoints;
constexpr double kLinesPerSecond = static_cast<double>(kRateHz) / kHop;
constexpr double kPerDb = 255.0 / 48;  // Brightness for a dB at the default contrast

size_t bin_of(double hz) { return static_cast<size_t>(std::lround(hz / kBinHz)); }

// Sound as a function of the time in seconds. Noise comes from the generator, which every run starts afresh
using Sound = std::function<double(double, std::mt19937 &)>;

double noise(std::mt19937 &random, double sigma) {
    std::normal_distribution<double> normal(0.0, 1.0);
    return sigma * normal(random);
}

struct Scope {
    std::array<int16_t, kFinePoints> fft{};
    std::unique_ptr<Spectrum> spectrum = std::make_unique<Spectrum>();
    std::mt19937 random{1};
    Sound sound;
    Look look;
    size_t samples = 0;
    size_t lines = 0;

    Scope(const Look &with, Sound of, bool fine = false) : sound(std::move(of)), look(with) {
        spectrum->init(fft.data(), transform, nullptr);
        spectrum->set_scale(look.low_hz, look.high_hz, fine);
        spectrum->set_source(look.source);
        spectrum->set_tuning(look);
    }

    double now() const { return static_cast<double>(samples) / kInputHz; }

    void play(double seconds, const std::function<void()> &each_line = {}) {
        std::array<int16_t, 480> block;
        for (const size_t end = samples + static_cast<size_t>(seconds * kInputHz); samples < end;) {
            for (int16_t &sample : block) {
                sample = static_cast<int16_t>(std::clamp<long>(std::lround(sound(now(), random)), -32767, 32767));
                ++samples;
            }
            std::span<const int16_t> left = block;
            while (spectrum->feed(left)) {
                ++lines;
                if (each_line) {
                    each_line();
                }
            }
        }
    }

    // The mean of each bin over the lines of the next so many seconds
    std::vector<double> mean(double seconds) {
        std::vector<double> sum(spectrum->bins(), 0);
        size_t count = 0;
        play(seconds, [&] {
            for (size_t k = 0; k < sum.size(); ++k) {
                sum[k] += spectrum->line()[k];
            }
            ++count;
        });
        for (double &value : sum) {
            value /= count;
        }
        return sum;
    }
};

double mean_of(const std::vector<double> &values, double from_hz, double to_hz) {
    double sum = 0;
    for (size_t k = bin_of(from_hz); k < bin_of(to_hz); ++k) {
        sum += values[k];
    }
    return sum / (bin_of(to_hz) - bin_of(from_hz));
}

Sound white(double sigma) {
    return [sigma](double, std::mt19937 &random) { return noise(random, sigma); };
}

// Noise that falls to both sides of 1 kHz by the time the lift has been added
Sound sloped(double sigma) {
    return [sigma, first = 0.0, second = 0.0](double, std::mt19937 &random) mutable {
        const double step = 1 - std::exp(-2 * kPi * 900 / kInputHz);
        first += step * (noise(random, sigma * 4) - first);
        second += step * (first - second);
        return second + noise(random, sigma / 40);
    };
}

Sound plus(Sound under, double hz, double amplitude) {
    return [under = std::move(under), hz, amplitude](double t, std::mt19937 &random) mutable {
        return under(t, random) + amplitude * std::sin(2 * kPi * hz * t);
    };
}

// Harmonics of a voice and hiss that fill the passband, in syllables of 3 to 5 a second, and pauses between phrases
Sound speech(double background, double loudness, double phrase_s, double pause_s) {
    struct Voice {
        double phase = 0, syllable = 0, rate = 4, level = 1, low = 0;
    };
    return [=, voice = Voice{}](double t, std::mt19937 &random) mutable {
        std::uniform_real_distribution<double> part(0.0, 1.0);
        voice.syllable += voice.rate / kInputHz;
        if (voice.syllable >= 1) {
            voice.syllable -= 1;
            voice.rate = 3 + 2 * part(random);
            voice.level = std::pow(10.0, -0.5 * part(random));  // Up to 10 dB softer
        }
        const bool pause = std::fmod(t, phrase_s + pause_s) >= phrase_s;
        const double envelope = pause ? 0 : voice.level * std::pow(std::max(0.0, std::sin(2 * kPi * voice.syllable)), 0.7);
        const double f0 = 125 + 20 * std::sin(2 * kPi * 0.7 * t);
        voice.phase += 2 * kPi * f0 / kInputHz;
        double sum = 0;
        for (int harmonic = 2; harmonic * f0 < 2900; ++harmonic) {
            const double hz = harmonic * f0;
            const double formants = 1 + 3 * std::exp(-std::pow((hz - 600) / 200, 2)) +
                                    2 * std::exp(-std::pow((hz - 1700) / 300, 2));
            sum += formants / std::sqrt(harmonic) * std::sin(harmonic * voice.phase);
        }
        const double hiss = noise(random, 0.6);
        return noise(random, background) + envelope * loudness * (sum / 6 + hiss / 4);
    };
}

// CW at 20 words a minute: dots and dashes, and longer spaces now and then
Sound keying(double background, double hz, double amplitude) {
    struct Key {
        double until = 0;
        bool down = false;
        double shaped = 0;
    };
    return [=, key = Key{}](double t, std::mt19937 &random) mutable {
        constexpr double kDot = 0.06;
        if (t >= key.until) {
            const int of = static_cast<int>(random() % 10);
            key.down = !key.down;
            key.until = t + kDot * (key.down ? (of < 5 ? 1 : 3) : of < 6 ? 1 : of < 9 ? 3 : 7);
        }
        key.shaped += ((key.down ? 1.0 : 0.0) - key.shaped) / 200;  // Some 5 ms
        return noise(random, background) + key.shaped * amplitude * std::sin(2 * kPi * hz * t);
    };
}

Look ssb(Tuning tuning = {}) {
    Look look;
    look.low_hz = 96;
    look.high_hz = 2904;
    look.passband_low_hz = 200;
    look.passband_high_hz = 2800;
    look.tuning = tuning;
    return look;
}

// The number was taken with the code from before 0 Hz was drawn as 1 bin up, which gave the same lines as the code
// from before there were any settings
void the_defaults_give_the_lines_of_before() {
    auto spectrum = std::make_unique<Spectrum>();
    TEST_ASSERT_EQUAL_HEX64(0x1fbbbf6502188212ull, old_lines::hash(*spectrum));
}

// Each dB of gain is a dB of brightness, to either side
void gain_moves_the_black_level() {
    const Sound sound = plus(white(300), 1000, 1500);
    Scope as_is(ssb(), sound);
    as_is.play(2);
    for (const int gain : {-12, -6, 6, 12}) {
        Scope moved(ssb({.gain_db = static_cast<int8_t>(gain)}), sound);
        moved.play(2);
        int compared = 0;
        for (size_t k = bin_of(96); k <= bin_of(2900); ++k) {
            const int was = as_is.spectrum->line()[k], is = moved.spectrum->line()[k];
            if (was > 66 && was < 189) {  // Room for 12 dB to either side
                TEST_ASSERT_INT_WITHIN(1, was + static_cast<int>(std::floor(gain * kPerDb)), is);
                ++compared;
            }
        }
        TEST_ASSERT_GREATER_THAN(0, compared);
    }
}

void contrast_sets_the_range_from_black_to_white() {
    const Sound sound = plus(white(300), 1000, 1500);
    Scope as_is(ssb(), sound);
    as_is.play(2);
    for (int contrast = 0; contrast <= 10; ++contrast) {
        Scope other(ssb({.contrast = static_cast<uint8_t>(contrast)}), sound);
        other.play(2);
        for (size_t k = bin_of(96); k <= bin_of(2900); ++k) {
            const int was = as_is.spectrum->line()[k], is = other.spectrum->line()[k];
            if (was > 0 && was < 255) {
                const int want = static_cast<int>(was * 48.0 / range_db(contrast));
                TEST_ASSERT_INT_WITHIN(6, std::min(255, want), is);
            }
        }
    }
    TEST_ASSERT_EQUAL(68, range_db(0));
    TEST_ASSERT_EQUAL(48, range_db(5));
    TEST_ASSERT_EQUAL(28, range_db(10));
}

// How much the noise flickers from line to line
double flicker(int averaging) {
    Scope scope(ssb({.gain_db = 12, .averaging = static_cast<uint8_t>(averaging)}), white(300));
    scope.play(2);
    Spectrum::Line before = scope.spectrum->line();
    double sum = 0;
    size_t count = 0;
    scope.play(2, [&] {
        for (size_t k = bin_of(200); k < bin_of(2800); ++k) {
            sum += std::abs(scope.spectrum->line()[k] - before[k]);
            ++count;
        }
        before = scope.spectrum->line();
    });
    return sum / count;
}

void averaging_calms_the_noise_more_at_each_step() {
    double last = flicker(0);
    for (int averaging = 1; averaging <= 3; ++averaging) {
        const double now = flicker(averaging);
        std::printf("averaging %d: %.1f a line, before %.1f\n", averaging, now, last);
        TEST_ASSERT_TRUE(now < 0.85 * last);
        last = now;
    }
}

// Rounded, a steady tone stands as bright as without averaging; and switching it does not move the black level at once,
// nor passes for a change of gain
void averaging_does_not_move_the_black_level() {
    const Sound sound = plus(white(300), 1000, 1500);
    Scope as_is(ssb(), sound);
    Scope scope(ssb(), sound);
    as_is.play(4);
    scope.play(4);
    const int32_t before = scope.spectrum->floor_q8();
    int32_t last = before, most_a_line = 0, most_off = 0;
    bool fast = false;
    for (const int averaging : {3, 0, 1, 3}) {
        scope.look.tuning.averaging = static_cast<uint8_t>(averaging);
        scope.spectrum->set_tuning(scope.look);
        scope.play(4, [&] {
            const int32_t now = scope.spectrum->floor_q8();
            most_a_line = std::max(most_a_line, std::abs(now - last));
            most_off = std::max(most_off, std::abs(now - before));
            last = now;
            fast |= scope.spectrum->following_fast();
        });
    }
    std::printf("the noise moves %.2f dB at most as averaging is switched, %.3f dB in a line\n", most_off / 256.0,
                most_a_line / 256.0);
    TEST_ASSERT_FALSE(fast);
    TEST_ASSERT_LESS_THAN(384, most_off);    // 1.5 dB
    TEST_ASSERT_LESS_THAN(32, most_a_line);  // An eighth of a dB
    scope.play(2);
    as_is.play(18);
    const size_t tone = bin_of(1000);
    TEST_ASSERT_FLOAT_WITHIN(2 * kPerDb, as_is.mean(2)[tone], scope.mean(2)[tone]);
}

// The first line of a whole window is not mixed with anything from before a new source, scale or silence
void averaging_starts_afresh() {
    const Sound sound = plus(white(300), 700, 3000);
    Scope as_is(ssb({.gain_db = 12}), sound);
    Scope averaged(ssb({.gain_db = 12, .averaging = 3}), sound);
    const auto first_whole = [](Scope &scope) {
        // A window is whole after kFftPoints samples, which the sixth line holds
        const size_t from = scope.lines;
        Spectrum::Line line{};
        scope.play(0.3, [&] {
            if (scope.lines == from + 6) {
                line = scope.spectrum->line();
            }
        });
        return line;
    };
    as_is.play(1);
    averaged.play(1);
    for (Scope *scope : {&as_is, &averaged}) {
        scope->spectrum->set_source(Source::Sent);
        scope->play(0.5);
        scope->spectrum->set_source(Source::Radio);
    }
    // Each source keeps its noise floor, which averaging has seen a little lower: that apart, the lines are the same
    Spectrum::Line a = first_whole(as_is), b = first_whole(averaged);
    const int brighter = static_cast<int>((as_is.spectrum->floor_q8() - averaged.spectrum->floor_q8()) / 256.0 * kPerDb);
    for (size_t k = 0; k < kBins; ++k) {
        if (a[k] > 20 && a[k] < 230) {
            TEST_ASSERT_INT_WITHIN(1, a[k] + brighter, b[k]);
        }
    }
    // A new scale forgets the floor too: the very same line
    for (Scope *scope : {&as_is, &averaged}) {
        scope->spectrum->set_scale(96, 2904);
        scope->spectrum->set_tuning(scope->look);
    }
    a = first_whole(as_is);
    b = first_whole(averaged);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(a.data(), b.data(), kBins);
    // And it does average: a little later they differ
    as_is.play(0.2);
    averaged.play(0.2);
    TEST_ASSERT_FALSE(as_is.spectrum->line() == averaged.spectrum->line());
}

// The mean of eight parts of the passband: how far the brightest and the darkest of them are apart, in dB
double slope_of(const std::vector<double> &mean) {
    double least = 255, most = 0;
    for (int part = 0; part < 8; ++part) {
        const double value = mean_of(mean, 220 + part * 320, 220 + (part + 1) * 320);
        least = std::min(least, value);
        most = std::max(most, value);
    }
    return (most - least) / kPerDb;
}

void flatten_takes_the_slope_out_of_the_passband() {
    Scope as_is(ssb({.gain_db = 12}), sloped(3000));
    Scope flat(ssb({.gain_db = 12, .flatten = true}), sloped(3000));
    as_is.play(6);
    flat.play(6);
    const std::vector<double> before = as_is.mean(3), after = flat.mean(3);
    std::printf("slope of the noise: %.1f dB, flattened %.1f dB\n", slope_of(before), slope_of(after));
    TEST_ASSERT_TRUE(slope_of(before) > 4);
    TEST_ASSERT_TRUE(slope_of(after) < 2);
    // Outside the filter nothing is added: it is as bright as the black level leaves it, which stays where it was
    TEST_ASSERT_INT_WITHIN(256, as_is.spectrum->floor_q8(), flat.spectrum->floor_q8());
    for (size_t k = 0; k < kBins; ++k) {
        if (k * kBinHz < 195 || k * kBinHz > 2805) {
            TEST_ASSERT_TRUE(after[k] <= before[k] + 2);
        }
    }
}

// A view of less than 1500 Hz has no lift, so white noise is flat in it
Look narrow(Tuning tuning = {}) {
    Look look = ssb(tuning);
    look.low_hz = 400;
    look.high_hz = 1850;
    look.passband_low_hz = 450;
    look.passband_high_hz = 1800;
    return look;
}

// In flat noise a steady carrier keeps its brightness within 2 dB, wherever it is between the edges of the filter
void flatten_keeps_a_steady_carrier() {
    double most_lost = 0;
    for (double hz = 460; hz < 1795; hz += 53.9) {
        for (const double amplitude : {500.0, 3000.0}) {  // Weak and strong
            Scope as_is(narrow(), plus(white(300), hz, amplitude));
            Scope flat(narrow({.flatten = true}), plus(white(300), hz, amplitude));
            as_is.play(8);
            flat.play(8);
            const size_t k = bin_of(hz);
            most_lost = std::max(most_lost, (as_is.mean(1)[k] - flat.mean(1)[k]) / kPerDb);
        }
    }
    std::printf("a carrier in flat noise loses at most %.2f dB\n", most_lost);
    TEST_ASSERT_TRUE(most_lost < 2);
}

// In sloped noise it keeps its height above the noise beside it, also a keyed one
void flatten_keeps_a_carrier_above_sloped_noise() {
    double most_lost = 0;
    for (double hz = 300; hz < 2700; hz += 233.7) {
        for (const bool keyed : {false, true}) {
            const auto sound = [&] {
                if (!keyed) {
                    return plus(sloped(3000), hz, 1500);
                }
                return Sound([under = sloped(3000), key = keying(0, hz, 1500)](double t, std::mt19937 &random) mutable {
                    return under(t, random) + key(t, random);
                });
            };
            Scope as_is(ssb({.gain_db = 12, .contrast = 0}), sound());
            Scope flat(ssb({.gain_db = 12, .contrast = 0, .flatten = true}), sound());
            as_is.play(8);
            flat.play(8);
            const size_t k = bin_of(hz);
            const auto above = [&](Scope &scope) {
                double sum = 0;
                size_t count = 0;
                scope.play(2, [&] {
                    const Spectrum::Line &line = scope.spectrum->line();
                    double beside = 0;
                    for (int off = 8; off < 16; ++off) {
                        beside += line[k - off] + line[k + off];
                    }
                    if (line[k] - beside / 16 > 40) {  // Key down
                        sum += line[k] - beside / 16;
                        ++count;
                    }
                });
                TEST_ASSERT_GREATER_THAN(0, count);
                return sum / count;
            };
            most_lost = std::max(most_lost, (above(as_is) - above(flat)) / (255.0 / range_db(0)));
        }
    }
    std::printf("a carrier in sloped noise loses at most %.2f dB of its height\n", most_lost);
    TEST_ASSERT_TRUE(most_lost < 2);
}

// Narrow filters, what is sent and the sidetone are as without it
void flatten_leaves_the_rest_alone() {
    const auto same = [](Look look) {
        Look on = look;
        on.tuning.flatten = true;
        Scope as_is(look, sloped(3000)), flat(on, sloped(3000));
        as_is.play(3);
        flat.play(3);
        TEST_ASSERT_TRUE(as_is.spectrum->line() == flat.spectrum->line());
    };
    Look cw = ssb({.gain_db = 12});
    cw.low_hz = 430;
    cw.high_hz = 970;
    cw.passband_low_hz = 450;
    cw.passband_high_hz = 950;
    same(cw);
    Look sidetone = ssb({.gain_db = 12});
    sidetone.transmit = true;
    same(sidetone);
    Look sent = sidetone;
    sent.source = Source::Sent;
    same(sent);
    Look unknown = ssb({.gain_db = 12});
    unknown.passband_low_hz = unknown.passband_high_hz = -1;
    same(unknown);
}

// Flatten on the radio's noise: its level changes across the filter, and falls steeply at both ends

// Power in dB at 18 places across the filter, in dB / 256 from the middle one, as measured on a radio
constexpr std::array<int, 18> kRadioShape{-4257, -2466, -675, 0,   0,   0,   1251, 2151, 2151,
                                          1359,  1222,  935,  309, 544, -10, -10,  -664, -1318};
constexpr std::array<int, 18> kOtherShape{-1279, -587, 105,  855,  855,  565,  365,   365,   37,
                                          37,    37,   -37,  -413, -870, -955, -1098, -1599, -2100};

// Noise of this rms whose power follows db(hz), periodic in 11 s: made backwards from its spectrum
Sound shaped(const std::function<double(double)> &db, double rms) {
    constexpr size_t n = 1 << 19;
    std::vector<std::complex<double>> a(n, 0);
    std::mt19937 random(5);
    std::uniform_real_distribution<double> phase(0, 2 * kPi);
    for (size_t k = 1; k < n / 2; ++k) {
        const double level = db(static_cast<double>(k) * kInputHz / n);
        if (level > -150) {
            a[k] = std::polar(std::pow(10.0, level / 20), phase(random));
            a[n - k] = std::conj(a[k]);
        }
    }
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j |= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (size_t half = 1; half < n; half *= 2) {
        const std::complex<double> turn = std::polar(1.0, kPi / half);
        for (size_t at = 0; at < n; at += 2 * half) {
            std::complex<double> w = 1;
            for (size_t k = 0; k < half; ++k, w *= turn) {
                const std::complex<double> u = a[at + k], v = a[at + half + k] * w;
                a[at + k] = u + v;
                a[at + half + k] = u - v;
            }
        }
    }
    double square = 0;
    for (const auto &value : a) {
        square += value.real() * value.real();
    }
    auto samples = std::make_shared<std::vector<float>>(n);
    for (size_t i = 0; i < n; ++i) {
        (*samples)[i] = static_cast<float>(a[i].real() * rms / std::sqrt(square / n));
    }
    return [samples, at = size_t{0}](double, std::mt19937 &) mutable {
        const float value = (*samples)[at];
        at = (at + 1) % samples->size();
        return static_cast<double>(value);
    };
}

// The radio's noise of a shape in a filter of 0 to 3400 Hz, as it shows after the lift, 27 dB down in its outer 100 Hz.
// Nothing is sent above `top`
Sound radio_noise(const std::array<int, 18> &shape, double top = 3600) {
    return shaped(
        [&shape, top](double hz) {
            const auto center = [](int i) { return (1 + (i + 0.5) * 290.0 / 18) * kBinHz; };
            int i = 0;
            while (i < 16 && hz >= center(i + 1)) {
                ++i;
            }
            const double t = std::clamp((hz - center(i)) / (center(i + 1) - center(i)), 0.0, 1.0);
            double db = (shape[i] + t * (shape[i + 1] - shape[i])) / 256 - (hz > 300 ? 5 * std::log2(hz / 300) : 0);
            db -= 27 * std::clamp((100 - hz) / 100, 0.0, 1.0) + 27 * std::clamp((hz - 3300) / 100, 0.0, 1.0);
            db -= std::max(0.0, hz - 3400) * 0.3;
            return hz > top ? -200.0 : db;
        },
        2500);
}

Look wide(bool flatten, int averaging = 0, int gain = 40) {
    Look look;
    look.low_hz = look.passband_low_hz = 0;
    look.high_hz = look.passband_high_hz = 3400;
    look.tuning = {.gain_db = static_cast<int8_t>(gain),
                   .contrast = 0,
                   .averaging = static_cast<uint8_t>(averaging),
                   .flatten = flatten};
    return look;
}

constexpr double kWidePerDb = 255.0 / 68;  // At contrast 0

// The mean of each 100 Hz of the next so many seconds, in dB from the middle one
std::vector<double> slices(Scope &scope, double seconds) {
    const std::vector<double> mean = scope.mean(seconds);
    std::vector<double> out;
    for (int from = 0; from + 100 <= 3400; from += 100) {
        double sum = 0;
        int count = 0;
        const double bin_hz = static_cast<double>(kRateHz) / scope.spectrum->points();
        for (size_t k = 0; k < mean.size(); ++k) {
            if (k * bin_hz >= from && k * bin_hz < from + 100) {
                sum += mean[k] / kWidePerDb;
                ++count;
            }
        }
        out.push_back(sum / count);
    }
    std::vector<double> sorted = out;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
    const double middle = sorted[sorted.size() / 2];
    for (double &value : out) {
        value -= middle;
    }
    return out;
}

// The farthest from the middle, of all slices from the `first`
double worst(const std::vector<double> &values, size_t first = 0) {
    double most = 0;
    for (size_t i = first; i < values.size(); ++i) {
        most = std::max(most, std::abs(values[i]));
    }
    return most;
}

// What flatten takes off one scope more than another, in dB: the mean over these frequencies
double taken_more(const Scope &scope, const Scope &than, double from_hz, double to_hz) {
    double sum = 0;
    size_t count = 0;
    for (size_t k = bin_of(from_hz); k < bin_of(to_hz); ++k, ++count) {
        sum += (scope.spectrum->taken_q8(k) - than.spectrum->taken_q8(k)) / 256.0;
    }
    return sum / count;
}

// The same in the 100 Hz where it is the most, either way
double most_taken_more(const Scope &scope, const Scope &than) {
    double most = 0;
    for (double from = 0; from + 100 <= 3400; from += 100) {
        most = std::max(most, std::abs(taken_more(scope, than, from, from + 100)));
    }
    return most;
}

void flatten_evens_the_radios_noise_to_the_edges() {
    for (const auto *shape : {&kRadioShape, &kOtherShape}) {
        for (const auto &[averaging, fine] : {std::pair{0, false}, {3, false}, {0, true}, {3, true}}) {
            const Sound sound = radio_noise(*shape);
            Scope off(wide(false, averaging), sound, fine);
            off.play(1);
            const double before = worst(slices(off, 4));
            double after[2];
            int i = 0;
            for (const double learned : {1.0, 3.0}) {
                Scope flat(wide(true, averaging), sound, fine);
                flat.play(learned);
                const std::vector<double> at = slices(flat, 4);
                for (const double value : at) {
                    std::printf(" %.1f", value);
                }
                std::printf("\n");
                // The first 100 Hz of the first shape lie up to 45 dB down, more than is raised
                after[i] = worst(at, shape == &kRadioShape ? 1 : 0);
                TEST_ASSERT_TRUE(std::abs(at[0]) < 4);
                ++i;
            }
            std::printf("averaging %d%s: %.1f dB from even, flatten after 1 s %.1f dB, after 3 s %.1f dB\n", averaging,
                        fine ? ", finer" : "", before, after[0], after[1]);
            TEST_ASSERT_TRUE(before > 15);
            TEST_ASSERT_TRUE(after[0] < 2.5);
            TEST_ASSERT_TRUE(after[1] < 1.6);
        }
    }
}

// Where the radio sends nothing, flatten must not make a bright band of it
void flatten_does_not_raise_nothing() {
    Scope flat(wide(true, 0, 6), radio_noise(kOtherShape, 2700));
    flat.play(6);
    const std::vector<double> mean = flat.mean(3);
    std::printf("nothing above 2700 Hz: %.1f there, %.1f in the noise below\n", mean_of(mean, 2800, 3400) / kWidePerDb,
                mean_of(mean, 500, 2500) / kWidePerDb);
    TEST_ASSERT_TRUE(mean_of(mean, 2800, 3400) <= mean_of(mean, 500, 2500));
}

// Two carriers 25 Hz apart are one hump in the usual bins, of 11.7 Hz, and two with the finer ones, of 5.9 Hz
void finer_bins_tell_close_tones_apart() {
    const Sound sound = [](double t, std::mt19937 &random) {
        return noise(random, 30) + 2000 * (std::sin(2 * kPi * 700 * t) + std::sin(2 * kPi * 725 * t + 1));
    };
    Look look;
    look.low_hz = 500;
    look.high_hz = 900;
    for (const bool fine : {false, true}) {
        Scope scope(look, sound, fine);
        TEST_ASSERT_EQUAL(fine ? kFinePoints : kFftPoints, scope.spectrum->points());
        scope.play(1);
        const std::vector<double> mean = scope.mean(2);
        const auto bin = [&scope](double hz) {
            return static_cast<size_t>(std::lround(hz * scope.spectrum->points() / kRateHz));
        };
        const double lower = *std::max_element(mean.begin() + bin(690), mean.begin() + bin(712));
        const double upper = *std::max_element(mean.begin() + bin(713), mean.begin() + bin(735));
        const double between = *std::min_element(mean.begin() + bin(706), mean.begin() + bin(720) + 1);
        const double dip = std::min(lower, upper) - between;
        std::printf("%s: %.0f and %.0f, %.0f between\n", fine ? "finer" : "usual", lower, upper, between);
        if (fine) {
            TEST_ASSERT_GREATER_THAN(30, static_cast<int>(dip));
        } else {
            TEST_ASSERT_LESS_THAN(10, static_cast<int>(dip));
        }
    }
}

// Half as many lines, and the noise is learned as soon: after a jump of 12 dB it is followed again in the same time
void finer_bins_give_half_the_lines_and_learn_the_noise_as_soon() {
    Look look;
    double took[2];
    for (const bool fine : {false, true}) {
        double loud_from = 1e9;
        const Sound jumps = [&loud_from](double t, std::mt19937 &random) {
            return noise(random, t < loud_from ? 300 : 1200);
        };
        Scope scope(look, jumps, fine);
        scope.play(3);
        TEST_ASSERT_INT_WITHIN(2, fine ? 90 : 180, static_cast<int>(scope.lines));
        const int32_t before = scope.spectrum->floor_q8();
        loud_from = scope.now();
        double reached = -1;
        scope.play(4, [&] {
            if (reached < 0 && scope.spectrum->floor_q8() > before + (11 << 8)) {
                reached = scope.now() - loud_from;
            }
        });
        TEST_ASSERT_TRUE(reached > 0);
        took[fine] = reached;
    }
    std::printf("the noise 12 dB up is followed after %.2f s, finer %.2f s\n", took[0], took[1]);
    TEST_ASSERT_TRUE(took[1] < took[0] + 0.3 && took[1] > took[0] - 0.3);
}

// The line stays what it is for the curve. The waterfall's has its black 7 dB lower and its white at the same level
void the_classic_colors_have_their_black_lower() {
    const Sound sound = [](double t, std::mt19937 &random) {
        return noise(random, 300) + 3000 * std::sin(2 * kPi * 1500 * t);
    };
    Look look;
    Scope blue(look, sound);
    look.tuning.colors = Colors::Classic;
    Scope classic(look, sound);
    blue.play(3);
    classic.play(3);
    TEST_ASSERT_TRUE(blue.spectrum->line() == blue.spectrum->shade());
    TEST_ASSERT_TRUE(blue.spectrum->line() == classic.spectrum->line());
    const Spectrum::Line &line = classic.spectrum->line();
    const Spectrum::Line &shade = classic.spectrum->shade();
    constexpr double kRangeDb = 48, kDropDb = 7;
    int dark = 0;
    for (size_t k = 0; k < kBins; ++k) {
        if (line[k] > 0 && line[k] < 255) {
            const double db = line[k] * kRangeDb / 255 + kDropDb;
            TEST_ASSERT_FLOAT_WITHIN(1.5, db * 255 / (kRangeDb + kDropDb), shade[k]);
        }
        TEST_ASSERT_EQUAL(line[k] == 255, shade[k] == 255);
        dark += line[k] == 0 && shade[k] > 0;
    }
    TEST_ASSERT_GREATER_THAN(100, dark);  // Noise that the curve leaves at its baseline
}

// 0 Hz holds no sound, only what is off from zero: the rounding of the window's product, and what the radio itself is
// off. With nothing below 100 Hz, as from a radio, flatten lifts that stretch, and 0 Hz must stay as dark as beside it
void nothing_stands_at_the_left_edge() {
    const auto low_cut = [](double hz) { return hz < 100 ? -60.0 : hz <= 3300 ? 0.0 : -200.0; };
    for (const double offset : {0.0, 1.0}) {
        Look look = wide(true, 3, 10);
        look.tuning.contrast = 8;
        Scope scope(look, [under = shaped(low_cut, 20), offset](double t, std::mt19937 &random) mutable {
            return under(t, random) + offset;
        });
        scope.play(6);
        const std::vector<double> mean = scope.mean(3);
        std::printf("offset %.0f: the lowest bins show %.1f %.1f %.1f %.1f %.1f, the noise %.1f\n", offset, mean[0],
                    mean[1], mean[2], mean[3], mean[4], mean_of(mean, 500, 2500));
        TEST_ASSERT_TRUE(mean_of(mean, 500, 2500) > 20);  // All of the noise shows at this gain
        for (size_t k = 0; k < 5; ++k) {
            TEST_ASSERT_TRUE(mean[k] < 10);
        }
    }
}

// A change of the gain is not one of the noise's shape, told or not
void flatten_holds_over_a_change_of_gain() {
    for (const bool told : {false, true}) {
        double gain = 1;
        const Sound under = radio_noise(kRadioShape);
        Scope flat(wide(true), [&gain, under = under](double t, std::mt19937 &random) mutable { return gain * under(t, random); });
        Scope ref(wide(true), under);
        flat.play(6);
        ref.play(6);
        for (const double to : {3.0, 0.5}) {
            gain = to;
            if (told) {
                flat.spectrum->follow_fast();
            }
            flat.play(8);
            ref.play(8);
            std::printf("gain %.1f, %s: flatten moves %.2f dB at most\n", to, told ? "told" : "not told",
                        most_taken_more(flat, ref));
            TEST_ASSERT_TRUE(most_taken_more(flat, ref) < 1.5);
        }
    }
}

// Noise, and what `on` says on top of it from when it is set
struct Over {
    std::shared_ptr<bool> on = std::make_shared<bool>(false);
    Scope scope;
    Over(const Look &look, Sound under, Sound over)
        : scope(look, [on = on, under = std::move(under), over = std::move(over)](double t, std::mt19937 &random) mutable {
              const double value = over(t, random);
              return under(t, random) + (*on ? value : 0);
          }) {}
};

void speech_hardly_moves_flatten() {
    for (const double loudness : {3000.0, 16000.0}) {
        for (const auto &[phrase, pause] : {std::pair{2.3, 0.6}, std::pair{7.0, 0.3}}) {
            Over talk(wide(true), radio_noise(kRadioShape), speech(0, loudness, phrase, pause));
            Scope ref(wide(true), radio_noise(kRadioShape));
            talk.scope.play(6);
            ref.play(6);
            *talk.on = true;
            double most = 0;
            for (int second = 0; second < 20; ++second) {
                talk.scope.play(1);
                ref.play(1);
                most = std::max(most, most_taken_more(talk.scope, ref));
            }
            *talk.on = false;
            talk.scope.play(10);
            ref.play(10);
            const double after = most_taken_more(talk.scope, ref);
            std::printf("speech %.0f, %.1f/%.1f s: flatten moves %.2f dB at most, %.2f dB 10 s after\n", loudness, phrase, pause,
                        most, after);
            TEST_ASSERT_TRUE(most < 1.5);
            TEST_ASSERT_TRUE(after < 1.5);
        }
    }
}

// Steady, and keyed with dots of 48 ms: what a minute takes of them, against the noise alone
void flatten_keeps_signals_for_a_minute() {
    double steady = 0, keyed = 0, keyed_at_the_end = 0;
    for (const double hz : {130.0, 713.0, 1297.0, 2464.0, 3047.0}) {
        for (const double amplitude : {400.0, 3000.0}) {
            for (const bool is_keyed : {false, true}) {
                const Sound signal = [=](double t, std::mt19937 &) {
                    const double at = std::fmod(t, 0.096), edge = 0.005;
                    double envelope = 1;
                    if (is_keyed) {
                        envelope = at < 0.048 ? std::min(1.0, at / edge) : std::max(0.0, 1 - (at - 0.048) / edge);
                    }
                    return envelope * amplitude * std::sin(2 * kPi * hz * t);
                };
                Over with(wide(true), radio_noise(kRadioShape), signal);
                Scope ref(wide(true), radio_noise(kRadioShape));
                with.scope.play(5);
                ref.play(5);
                *with.on = true;
                with.scope.play(60);
                ref.play(60);
                const double lost = (with.scope.spectrum->taken_q8(bin_of(hz)) - ref.spectrum->taken_q8(bin_of(hz))) / 256.0;
                // At 130 Hz the noise is some 15 dB down, and the signal as much higher above it
                double &of = !is_keyed ? steady : hz < 200 ? keyed_at_the_end : keyed;
                of = std::max(of, lost);
            }
        }
    }
    std::printf("after a minute a carrier loses %.2f dB, a keyed one %.2f dB, at the steep end %.2f dB\n", steady, keyed,
                keyed_at_the_end);
    TEST_ASSERT_TRUE(steady < 2);
    TEST_ASSERT_TRUE(keyed < 2);
    TEST_ASSERT_TRUE(keyed_at_the_end < 3);
}

// A signal narrower than the filter must never look as if it filled it: with a voice of 300 to 2400 Hz in a filter of
// 0 to 3400, what is above stays as dark as noise is, and the voice keeps its contrast to it
void flatten_keeps_a_narrow_voice_narrow() {
    const auto voice = [](double phrase, double pause) {
        // The voice's harmonics between 300 and 2400 Hz, without the hiss, which would be all over
        return Sound([=, phase = 0.0, syllable = 0.0](double t, std::mt19937 &) mutable {
            syllable += 4.0 / kInputHz;
            const bool quiet = pause > 0 && std::fmod(t, phrase + pause) >= phrase;
            const double envelope = quiet ? 0 : std::pow(std::max(0.0, std::sin(2 * kPi * syllable)), 0.7);
            const double f0 = 125 + 20 * std::sin(2 * kPi * 0.7 * t);
            phase += 2 * kPi * f0 / kInputHz;
            double sum = 0;
            for (int harmonic = 3; harmonic * f0 < 2400; ++harmonic) {
                sum += std::sin(harmonic * phase) / std::sqrt(harmonic);
            }
            return envelope * 1000 * sum;
        });
    };
    struct Case {
        const char *what;
        Sound over;
        bool learned;  // From noise alone, before it starts
        double seconds;
    };
    const Sound data = shaped([](double hz) { return hz >= 300 && hz <= 2400 ? 0.0 : -200.0; }, 3000);
    const Case cases[] = {{"a voice with pauses, 2 minutes", voice(2.3, 0.6), true, 120},
                          {"a dense voice, 30 s", voice(100, 0), true, 30},
                          {"a data mode, 60 s", data, true, 60},
                          {"switched on in a voice", voice(2.3, 0.6), false, 20},
                          {"switched on in a dense voice", voice(100, 0), false, 20}};
    for (const Case &of : cases) {
        Over with(wide(true), radio_noise(kRadioShape), of.over);
        Scope ref(wide(true), radio_noise(kRadioShape));
        ref.play(8);
        if (of.learned) {
            with.scope.play(6);
        }
        *with.on = true;
        double lost = 0, raised = 0;
        for (double t = 1; t <= of.seconds; ++t) {
            with.scope.play(1);
            // More taken off the voice's part than off the part above it
            const double above = taken_more(with.scope, ref, 2450, 3400);
            lost = std::max(lost, taken_more(with.scope, ref, 300, 2400) - above);
            raised = std::max(raised, -above);
        }
        std::printf("%s: contrast down %.2f dB at most, the noise above raised %.2f dB\n", of.what, lost, raised);
        TEST_ASSERT_TRUE(lost < 2);
        TEST_ASSERT_TRUE(raised < 1.5);
    }
}

// Averaging calms the noise and leaves signals their brightness. In the narrow view, where white noise is flat

// The brightness of a bin above the noise in dB, line by line
struct Trace {
    std::vector<double> at, above;
};

Sound both(Sound under, Sound over) {
    return [under = std::move(under), over = std::move(over)](double t, std::mt19937 &random) mutable {
        const double value = under(t, random);
        return value + over(t, random);
    };
}

Trace trace(int averaging, const Sound &signal, double seconds) {
    Scope scope(narrow({.gain_db = 20, .contrast = 0, .averaging = static_cast<uint8_t>(averaging)}),
                both(white(300), signal));
    scope.play(2);
    Trace out;
    std::vector<uint8_t> noise_bins;
    scope.play(seconds, [&] {
        const Spectrum::Line &line = scope.spectrum->line();
        noise_bins.assign(line.begin() + bin_of(1200), line.begin() + bin_of(1800));
        std::nth_element(noise_bins.begin(), noise_bins.begin() + noise_bins.size() / 2, noise_bins.end());
        out.at.push_back(scope.now());
        out.above.push_back((line[bin_of(1000)] - noise_bins[noise_bins.size() / 2]) / kWidePerDb);
    });
    return out;
}

// The mean over the periods of the highest line, and of the lowest
std::pair<double, double> peak_and_low(const Trace &trace, double period) {
    double peaks = 0, lows = 0;
    int count = 0;
    for (double from = 2.1; from + period < trace.at.back(); from += period, ++count) {
        double most = -100, least = 100;
        for (size_t i = 0; i < trace.at.size(); ++i) {
            if (trace.at[i] >= from && trace.at[i] < from + period) {
                most = std::max(most, trace.above[i]);
                least = std::min(least, trace.above[i]);
            }
        }
        peaks += most;
        lows += least;
    }
    return {peaks / count, lows / count};
}

// The tone's amplitude that is so many dB above the noise in the middle of it, without averaging
double amplitude_above(double db) {
    static double at_1000 = 0;
    if (at_1000 == 0) {
        const Trace of = trace(0, [](double t, std::mt19937 &) { return 1000 * std::sin(2 * kPi * 85 * kBinHz * t); }, 4);
        for (const double value : of.above) {
            at_1000 += value / of.above.size();
        }
    }
    return 1000 * std::pow(10.0, (db - at_1000) / 20);
}

void averaging_keeps_signals_bright() {
    constexpr std::array<double, 4> kMostLost{0, 0.5, 1.5, 3.0};  // At 10 dB above the noise
    for (const double db : {10.0, 20.0, 30.0}) {
        const double amplitude = amplitude_above(db);
        // CW at 25 words a minute, and a tone in syllables of 4 a second
        const Sound dots = [amplitude](double t, std::mt19937 &) {
            const double at = std::fmod(t, 0.096), edge = 0.005;
            const double envelope = at < 0.048 ? std::min(1.0, at / edge) : std::max(0.0, 1 - (at - 0.048) / edge);
            return envelope * amplitude * std::sin(2 * kPi * 85 * kBinHz * t);
        };
        const Sound syllables = [amplitude](double t, std::mt19937 &) {
            const double envelope = std::pow(std::max(0.0, std::sin(2 * kPi * 4 * t)), 0.7);
            return envelope * amplitude * std::sin(2 * kPi * 85 * kBinHz * t);
        };
        for (const bool cw : {true, false}) {
            const double period = cw ? 0.096 : 0.25;
            const double off = peak_and_low(trace(0, cw ? dots : syllables, 8), period).first;
            std::printf("%s %.0f dB: lost", cw ? "CW" : "syllables", db);
            for (int averaging = 1; averaging <= 3; ++averaging) {
                const auto [peak, low] = peak_and_low(trace(averaging, cw ? dots : syllables, 8), period);
                std::printf(" %.1f", off - peak);
                TEST_ASSERT_TRUE(off - peak < (db < 15 ? kMostLost[averaging] : 0.5));
                if (db < 25 && cw && averaging == 3) {  // The dots stay apart, the weak ones too
                    std::printf(" (%.1f dB between the dots)", peak - low);
                    TEST_ASSERT_TRUE(peak - low > (db < 15 ? 4 : 10));
                }
            }
            std::printf(" dB\n");
        }
    }
    // A weak carrier is not dimmer for it
    for (const double db : {4.0, 6.0}) {
        const double amplitude = amplitude_above(db);
        const Sound carrier = [amplitude](double t, std::mt19937 &) { return amplitude * std::sin(2 * kPi * 85 * kBinHz * t); };
        const auto mean = [&](int averaging) {
            const Trace of = trace(averaging, carrier, 8);
            double sum = 0;
            for (const double value : of.above) {
                sum += value / of.above.size();
            }
            return sum;
        };
        TEST_ASSERT_TRUE(mean(3) > mean(0) - 0.3);
    }
}

// How long a signal of 10 and of 30 dB is still seen after its end: until within 3 dB of the noise, over ten ends
void averaging_leaves_no_tail() {
    constexpr std::array<double, 4> kBefore{0, 0.118, 0.170, 0.212};  // Before signals were taken as they are
    // With the finer bins, whose window holds a signal 85 ms longer and whose lines are 33 ms apart. A weight as of a
    // usual line would make the averaged tail longer
    constexpr std::array<double, 4> kFiner{0, 0.175, 0.175, 0.180};
    for (const auto &[db, fine] : {std::pair{10.0, false}, {30.0, false}, {10.0, true}, {30.0, true}}) {
        const double amplitude = amplitude_above(db);
        for (int averaging = 1; averaging <= 3; ++averaging) {
            double total = 0;
            for (int end = 0; end < 10; ++end) {
                const double stop = 2 + end * 0.0031;
                const Sound carrier = [amplitude, stop](double t, std::mt19937 &) {
                    return t < stop ? amplitude * std::sin(2 * kPi * 85 * kBinHz * t) : 0.0;
                };
                Scope scope(narrow({.gain_db = 20, .contrast = 0, .averaging = static_cast<uint8_t>(averaging)}),
                            both(white(300), carrier), fine);
                scope.play(1.9);
                double gone = -1;
                scope.play(1, [&] {
                    const Spectrum::Line &line = scope.spectrum->line();
                    const size_t per = fine ? 2 : 1;  // Bins in a usual one
                    std::vector<uint8_t> noise_bins(line.begin() + per * bin_of(1200),
                                                    line.begin() + per * bin_of(1800));
                    std::nth_element(noise_bins.begin(), noise_bins.begin() + noise_bins.size() / 2, noise_bins.end());
                    const double over_noise = (line[per * 85] - noise_bins[noise_bins.size() / 2]) / kWidePerDb;
                    if (gone < 0 && scope.now() > stop && over_noise < 3) {
                        gone = scope.now() - stop;
                    }
                });
                total += gone;
            }
            std::printf("averaging %d%s: a signal of %.0f dB is gone %.0f ms after it\n", averaging,
                        fine ? ", finer" : "", db, 100 * total);
            TEST_ASSERT_TRUE(total / 10 < (fine ? kFiner : kBefore)[averaging]);
        }
    }
}

// A steady signal near the noise is as bright as with the step there was before between noise and signal, within half a
// dB: at low, medium and high, what it showed then in dB of brightness
void averaging_keeps_a_weak_carrier_as_bright_as_before() {
    struct Was {
        double db;
        std::array<double, 3> shown;
    };
    constexpr Was kWas[] = {{3, {20.85, 21.35, 21.90}},
                            {6, {23.45, 23.92, 24.36}},
                            {8, {25.36, 25.69, 26.02}},
                            {10, {27.33, 27.50, 27.61}},
                            {20, {37.34, 37.47, 37.54}}};
    for (const Was &was : kWas) {
        const double amplitude = amplitude_above(was.db);
        std::printf("a carrier of %.0f dB shows", was.db);
        for (int averaging = 1; averaging <= 3; ++averaging) {
            Scope scope(narrow({.gain_db = 20, .contrast = 0, .averaging = static_cast<uint8_t>(averaging)}),
                        both(white(300), [amplitude](double t, std::mt19937 &) {
                            return amplitude * std::sin(2 * kPi * 85 * kBinHz * t);
                        }));
            scope.play(2);
            const double shown = scope.mean(20)[85] / kWidePerDb;
            std::printf(" %.2f", shown);
            TEST_ASSERT_TRUE(shown > was.shown[averaging - 1] - 0.5);
        }
        std::printf("\n");
    }
}

// Single bins of the noise that stand out of a row of the waterfall, the peak of two lines, by 9 dB and more over its
// middle: per thousand, at a gain that shows all the noise
double specks(int averaging) {
    Scope scope(narrow({.gain_db = 10, .contrast = 8, .averaging = static_cast<uint8_t>(averaging)}), white(300));
    scope.play(2);
    std::array<uint8_t, kBins> row{};
    size_t lines = 0, out = 0, all = 0;
    scope.play(30, [&] {
        for (size_t k = 0; k < kBins; ++k) {
            row[k] = std::max(row[k], scope.spectrum->line()[k]);
        }
        if (++lines % 2 == 0) {
            std::vector<uint8_t> bins(row.begin() + bin_of(500), row.begin() + bin_of(1750));
            std::nth_element(bins.begin(), bins.begin() + bins.size() / 2, bins.end());
            const double limit = bins[bins.size() / 2] + 9 * 255.0 / range_db(8);
            out += std::count_if(bins.begin(), bins.end(), [limit](uint8_t value) { return value > limit; });
            all += bins.size();
            row.fill(0);
        }
    });
    return 1000.0 * out / all;
}

// With the step there was before, a bin just across it stood as it was among calmed ones: 4.2, 8.7 and 9.4 per
// thousand at low, medium and high. Without averaging 0.76
void averaging_leaves_few_specks() {
    for (int averaging = 1; averaging <= 3; ++averaging) {
        const double now = specks(averaging);
        std::printf("averaging %d: %.2f specks per thousand bins\n", averaging, now);
        TEST_ASSERT_TRUE(now < 1.2);
    }
}

// The noise: how far its bins scatter in time in dB, and its middle
std::pair<double, double> scatter(int averaging) {
    Scope scope(narrow({.gain_db = 20, .contrast = 0, .averaging = static_cast<uint8_t>(averaging)}), white(300));
    scope.play(2);
    std::vector<double> sum(kBins, 0), squares(kBins, 0), all;
    size_t count = 0;
    scope.play(10, [&] {
        for (size_t k = bin_of(500); k < bin_of(1750); ++k) {
            const double db = scope.spectrum->line()[k] / kWidePerDb;
            sum[k] += db;
            squares[k] += db * db;
            all.push_back(db);
        }
        ++count;
    });
    double variance = 0;
    for (size_t k = bin_of(500); k < bin_of(1750); ++k) {
        const double mean = sum[k] / count;
        variance += squares[k] / count - mean * mean;
    }
    const double bins = bin_of(1750) - bin_of(500);
    std::nth_element(all.begin(), all.begin() + all.size() / 2, all.end());
    return {std::sqrt(variance / bins), all[all.size() / 2]};
}

void averaging_high_still_calms_the_noise() {
    const auto [off, off_middle] = scatter(0);
    const auto [high, high_middle] = scatter(3);
    std::printf("noise scatters %.2f dB, at HIGH %.2f dB, its middle moves %.2f dB\n", off, high, high_middle - off_middle);
    // Before signals were left out of it: 2.0 dB of 5.2
    TEST_ASSERT_TRUE(high < off - 0.8 * (off - 2.0));
    TEST_ASSERT_TRUE(std::abs(high_middle - off_middle) < 0.5);
}

// How often the sound was taken to have changed its gain
int taken_for_gain(Sound sound, double seconds) {
    Scope scope(ssb(), white(100));
    scope.play(2);
    scope.sound = std::move(sound);
    int times = 0;
    bool fast = false;
    scope.play(seconds, [&] {
        times += scope.spectrum->following_fast() && !fast;
        fast = scope.spectrum->following_fast();
    });
    return times;
}

void speech_is_not_taken_for_a_change_of_gain() {
    for (const double loudness : {1000.0, 4000.0, 16000.0}) {
        TEST_ASSERT_EQUAL(0, taken_for_gain(speech(100, loudness, 2.3, 0.6), 40));
        TEST_ASSERT_EQUAL(0, taken_for_gain(speech(100, loudness, 7, 0.3), 40));
    }
}

void keying_is_not_taken_for_a_change_of_gain() {
    for (const double amplitude : {1000.0, 16000.0}) {
        TEST_ASSERT_EQUAL(0, taken_for_gain(keying(100, 700, amplitude), 40));
    }
}

// Seconds until the noise is known within 1 dB of where it ends up, after the level changes by a factor
double recovery(double factor, bool told) {
    double sigma = 600;
    Scope scope(ssb(), [&sigma](double, std::mt19937 &random) { return noise(random, sigma); });
    scope.play(4);
    sigma *= factor;
    if (told) {
        scope.spectrum->follow_fast();
    }
    std::vector<int32_t> floor;
    scope.play(10, [&] { floor.push_back(scope.spectrum->floor_q8()); });
    double settled = 0;
    for (size_t i = floor.size() - 60; i < floor.size(); ++i) {
        settled += floor[i];
    }
    settled /= 60;
    size_t last_wrong = 0;
    for (size_t i = 0; i < floor.size(); ++i) {
        if (std::abs(floor[i] - settled) > 256) {
            last_wrong = i + 1;
        }
    }
    return last_wrong / kLinesPerSecond;
}

void a_change_of_gain_is_followed_fast() {
    const double up = recovery(std::pow(10.0, 0.5), false), down = recovery(std::pow(10.0, -0.5), false);
    const double told_up = recovery(std::pow(10.0, 0.5), true), told_down = recovery(std::pow(10.0, -0.5), true);
    std::printf("10 dB up: right after %.2f s, down: %.2f s. Told by the radio: %.2f s and %.2f s\n", up, down, told_up,
                told_down);
    TEST_ASSERT_TRUE(up < 1.4);
    TEST_ASSERT_TRUE(down < 0.9);
    TEST_ASSERT_TRUE(told_up < 0.5);
    TEST_ASSERT_TRUE(told_down < 0.5);
}

constexpr Tuning kCleanTuning = {
    .gain_db = 3, .contrast = 10, .averaging = 1, .flatten = true, .colors = Colors::Classic};

// Flat noise up to the edges of the view after some seconds
Look cleaned(int cleaning, Tuning tuning = kCleanTuning) {
    tuning.cleaning = static_cast<uint8_t>(cleaning);
    Look look = ssb(tuning);
    look.passband_low_hz = look.low_hz;
    look.passband_high_hz = look.high_hz;
    return look;
}

void without_cleaning_the_waterfall_is_that_of_before() {
    auto spectrum = std::make_unique<Spectrum>();
    TEST_ASSERT_EQUAL_HEX64(0xc37e892a16213eb4ull, old_lines::hash_of_waterfall(*spectrum));
}

// Runs the same sound through one scope for each setting, and gives each line of the three together
void side_by_side(const Look &off, const Sound &sound, bool fine, double seconds,
                  const std::function<void(double, const std::array<const Spectrum *, 3> &)> &each_line) {
    std::vector<std::unique_ptr<Scope>> scopes;
    for (int cleaning = 0; cleaning < 3; ++cleaning) {
        Look look = off;
        look.tuning.cleaning = static_cast<uint8_t>(cleaning);
        scopes.push_back(std::make_unique<Scope>(look, sound, fine));
    }
    const double line_s = (fine ? kFineHop : kHop) / static_cast<double>(kRateHz);
    while (scopes[0]->now() < seconds) {
        for (auto &scope : scopes) {
            scope->play(line_s);
        }
        each_line(scopes[0]->now(), {scopes[0]->spectrum.get(), scopes[1]->spectrum.get(), scopes[2]->spectrum.get()});
    }
}

// Specks are what stands out of the noise by itself: here what is brighter than nineteen of twenty bins without
void cleaning_fades_noise_and_its_specks() {
    for (const bool fine : {false, true}) {
        for (const uint8_t averaging : {0, 2}) {
            std::array<double, 3> sum{}, specks{};
            double count = 0;
            const int bright = averaging == 0 ? 95 : 80;
            Tuning tuning = kCleanTuning;
            tuning.averaging = averaging;
            side_by_side(cleaned(0, tuning), white(300), fine, 9, [&](double t, const auto &by) {
                if (t < 5) {
                    return;
                }
                TEST_ASSERT_TRUE(by[0]->line() == by[1]->line() && by[0]->line() == by[2]->line());  // The curve's
                for (size_t k = by[0]->points() * 300 / kRateHz; k < by[0]->points() * 2700 / kRateHz; ++k) {
                    for (size_t i = 0; i < 3; ++i) {
                        TEST_ASSERT_LESS_OR_EQUAL(by[0]->shade()[k], by[i]->shade()[k]);
                        sum[i] += by[i]->shade()[k];
                        specks[i] += by[i]->shade()[k] > bright;
                    }
                    ++count;
                }
            });
            char what[160];
            std::snprintf(what, sizeof what, "%s, averaging %d: brightness %.0f %.0f %.0f, specks %.4f %.4f %.4f",
                          fine ? "finer" : "usual", averaging, sum[0] / count, sum[1] / count, sum[2] / count,
                          specks[0] / count, specks[1] / count, specks[2] / count);
            TEST_ASSERT_TRUE_MESSAGE(sum[1] < 0.6 * sum[0], what);
            TEST_ASSERT_TRUE_MESSAGE(sum[2] < 0.25 * sum[0], what);
            TEST_ASSERT_TRUE_MESSAGE(specks[0] / count > 0.01, what);
            TEST_ASSERT_TRUE_MESSAGE(specks[1] < 0.6 * specks[0], what);
            TEST_ASSERT_TRUE_MESSAGE(specks[2] < 0.5 * specks[0], what);
        }
    }
}

// Tones 9 dB above the noise of their bin and more, at the edges of the view too
void cleaning_keeps_steady_tones() {
    for (const bool fine : {false, true}) {
        const double sigma = 300;
        // The power of the noise in a bin is that of 1.5 of them, and the window's
        const double bin_hz = static_cast<double>(kRateHz) / (fine ? kFinePoints : kFftPoints);
        const double amplitude = sigma * std::sqrt(2 * 1.5 * bin_hz / (kInputHz / 2) * std::pow(10, 0.9));
        constexpr std::array<double, 3> kTones = {100, 1000, 2900};
        Sound sound = white(sigma);
        for (const double hz : kTones) {
            sound = plus(sound, hz, amplitude);
        }
        std::array<std::array<double, 3>, 3> sum{};
        side_by_side(cleaned(0), sound, fine, 9, [&](double t, const auto &by) {
            for (size_t tone = 0; t > 6 && tone < 3; ++tone) {
                const size_t bin = std::lround(kTones[tone] / bin_hz);
                for (size_t i = 0; i < 3; ++i) {
                    sum[tone][i] += by[i]->shade()[bin];
                }
            }
        });
        for (const auto &of : sum) {
            TEST_ASSERT_TRUE(of[0] > 0);
            TEST_ASSERT_DOUBLE_WITHIN(0.02 * of[0], of[0], of[1]);
            TEST_ASSERT_DOUBLE_WITHIN(0.03 * of[0], of[0], of[2]);
        }
    }
}

// One dot of 55 ms after seconds of noise, 21 dB above that of its bin: from its first line on as bright as without
void cleaning_passes_a_strong_dot_at_once() {
    for (const bool fine : {false, true}) {
        const Sound sound = [](double t, std::mt19937 &random) {
            const bool down = t > 6 && t < 6.055;
            return noise(random, 300) + (down ? 180 * std::sin(2 * kPi * 1000 * t) : 0);
        };
        int lines = 0;
        side_by_side(cleaned(0), sound, fine, 6.4, [&](double, const auto &by) {
            const size_t bin = std::lround(1000.0 * by[0]->points() / kRateHz);
            const int with = by[0]->shade()[bin];
            if (with >= 150) {
                ++lines;
                TEST_ASSERT_EQUAL(with, by[1]->shade()[bin]);
                TEST_ASSERT_EQUAL(with, by[2]->shade()[bin]);
            }
        });
        TEST_ASSERT_GREATER_OR_EQUAL(fine ? 2 : 3, lines);
    }
}

// CW about 8 dB above the noise of its bin, which without cleaning is among the noise: what is left of it stands out
void cleaning_leaves_weak_keying_above_the_noise() {
    std::array<double, 3> key{}, beside{};
    side_by_side(cleaned(0), keying(300, 1000, 28), false, 16, [&](double t, const auto &by) {
        for (size_t i = 0; t > 5 && i < 3; ++i) {
            key[i] += by[i]->shade()[bin_of(1000)];
            beside[i] += by[i]->shade()[bin_of(1500)];
        }
    });
    std::printf("weak keying %.0f %.0f %.0f, noise %.0f %.0f %.0f\n", key[0], key[1], key[2], beside[0], beside[1],
                beside[2]);
    TEST_ASSERT_TRUE(key[1] > 0.8 * key[0]);
    TEST_ASSERT_TRUE(key[2] > 0.65 * key[0]);
    TEST_ASSERT_TRUE(key[1] / beside[1] > 1.4 * key[0] / beside[0]);
    TEST_ASSERT_TRUE(key[2] / beside[2] > 2.5 * key[0] / beside[0]);
}

// Of a loud tone nothing is left after a change: the lines are those of a spectrum that never heard it
// The picture of the microphone is as without it, whatever is set
void cleaning_leaves_the_sent_sound_alone() {
    Scope off(cleaned(0), white(300)), on(cleaned(2), white(300));
    for (Scope *scope : {&off, &on}) {
        scope->look.source = Source::Sent;
        scope->spectrum->set_source(Source::Sent);
        scope->spectrum->set_tuning(scope->look);
        scope->random.seed(5);
    }
    for (int line = 0; line < 300; ++line) {
        off.play(0.01);
        on.play(0.01);
        TEST_ASSERT_TRUE(off.spectrum->shade() == on.spectrum->shade());
    }
}

void cleaning_begins_anew() {
    const auto play_both = [](Scope &heard, Scope &fresh, const char *what) {
        heard.sound = fresh.sound = white(300);
        heard.random.seed(5);
        fresh.random.seed(5);
        for (int line = 0; line < 60; ++line) {
            heard.play(0.01);
            fresh.play(0.01);
            if (line > 5) {  // A new one by now
                TEST_ASSERT_TRUE_MESSAGE(heard.spectrum->shade() == fresh.spectrum->shade(), what);
            }
        }
    };
    const Sound loud = plus(white(300), 1000, 4000);
    {
        // Both take the noise of the radio alike, and only one of them follows what was lately there
        Scope heard(cleaned(2), loud), fresh(cleaned(0), loud);
        heard.play(2);
        fresh.play(2);
        for (Scope *scope : {&heard, &fresh}) {
            for (const Source source : {Source::Sent, Source::Radio}) {  // A transmission and back
                scope->look.source = source;
                scope->spectrum->set_source(source);
                scope->spectrum->set_tuning(scope->look);
            }
        }
        fresh.spectrum->set_tuning(cleaned(2));
        play_both(heard, fresh, "source");
    }
    for (const bool fine : {false, true}) {
        Scope heard(cleaned(2), loud), fresh(cleaned(2), loud);
        heard.play(2);
        for (Scope *scope : {&heard, &fresh}) {
            scope->spectrum->set_scale(400, 1600, fine);
            scope->spectrum->set_tuning(scope->look);
        }
        play_both(heard, fresh, fine ? "points" : "scale");
    }
    {
        Scope heard(cleaned(2), loud), fresh(cleaned(0), loud);
        heard.play(2);
        fresh.play(2);
        heard.spectrum->set_tuning(cleaned(0));
        play_both(heard, fresh, "off");
        for (Scope *scope : {&heard, &fresh}) {
            scope->spectrum->set_tuning(cleaned(1));
        }
        play_both(heard, fresh, "on again");
    }
}

// Black, and after it only what the noise is
void cleaning_takes_silence() {
    const Sound sound = [](double t, std::mt19937 &random) { return t > 2 && t < 4 ? 0 : noise(random, 300); };
    side_by_side(cleaned(0), sound, false, 6, [&](double t, const auto &by) {
        for (size_t k = bin_of(96); k <= bin_of(2900); ++k) {
            for (size_t i = 1; i < 3; ++i) {
                TEST_ASSERT_LESS_OR_EQUAL(by[0]->shade()[k], by[i]->shade()[k]);
                if (t > 2.2 && t < 4) {
                    TEST_ASSERT_EQUAL(0, by[i]->shade()[k]);
                }
            }
        }
    });
}

// The noise that comes up between the words by the radio's AGC, 8 dB in all bins, is dark too
void cleaning_goes_with_the_agc() {
    const Sound sound = [](double t, std::mt19937 &random) {
        return noise(random, t > 3 && std::fmod(t, 1.0) < 0.4 ? 750 : 300);
    };
    std::array<double, 3> up{};
    side_by_side(cleaned(0), sound, false, 9, [&](double t, const auto &by) {
        for (size_t k = bin_of(300); t > 3 && std::fmod(t, 1.0) > 0.1 && std::fmod(t, 1.0) < 0.4 && k < bin_of(2700); ++k) {
            for (size_t i = 0; i < 3; ++i) {
                up[i] += by[i]->shade()[k];
            }
        }
    });
    TEST_ASSERT_TRUE(up[1] < 0.75 * up[0]);
    TEST_ASSERT_TRUE(up[2] < 0.5 * up[0]);
}

void cleaning_takes_the_long_rows() {
    Tuning tuning = kCleanTuning;
    tuning.speed = Speed::Long;
    std::array<double, 3> tone{}, beside{};
    for (int cleaning = 0; cleaning < 3; ++cleaning) {
        Scope scope(cleaned(cleaning, tuning), plus(white(300), 1000, 25), true);
        Spectrum::Line row{};
        size_t lines = 0;
        scope.play(14, [&] {
            if (++lines % 8 == 0) {
                scope.spectrum->take_mean(row);
                if (scope.now() > 5) {
                    tone[cleaning] += row[2 * bin_of(1000)];
                    for (size_t k = 2 * bin_of(1200); k < 2 * bin_of(2600); ++k) {
                        beside[cleaning] += row[k];
                    }
                }
            }
        });
    }
    TEST_ASSERT_DOUBLE_WITHIN(0.02 * tone[0], tone[0], tone[1]);
    TEST_ASSERT_DOUBLE_WITHIN(0.03 * tone[0], tone[0], tone[2]);
    TEST_ASSERT_TRUE(beside[1] < 0.75 * beside[0]);
    TEST_ASSERT_TRUE(beside[2] < 0.5 * beside[0]);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_defaults_give_the_lines_of_before);
    RUN_TEST(gain_moves_the_black_level);
    RUN_TEST(contrast_sets_the_range_from_black_to_white);
    RUN_TEST(averaging_calms_the_noise_more_at_each_step);
    RUN_TEST(averaging_starts_afresh);
    RUN_TEST(averaging_does_not_move_the_black_level);
    RUN_TEST(flatten_takes_the_slope_out_of_the_passband);
    RUN_TEST(flatten_keeps_a_steady_carrier);
    RUN_TEST(flatten_keeps_a_carrier_above_sloped_noise);
    RUN_TEST(flatten_leaves_the_rest_alone);
    RUN_TEST(flatten_evens_the_radios_noise_to_the_edges);
    RUN_TEST(flatten_does_not_raise_nothing);
    RUN_TEST(nothing_stands_at_the_left_edge);
    RUN_TEST(the_classic_colors_have_their_black_lower);
    RUN_TEST(finer_bins_tell_close_tones_apart);
    RUN_TEST(finer_bins_give_half_the_lines_and_learn_the_noise_as_soon);
    RUN_TEST(flatten_holds_over_a_change_of_gain);
    RUN_TEST(speech_hardly_moves_flatten);
    RUN_TEST(flatten_keeps_signals_for_a_minute);
    RUN_TEST(flatten_keeps_a_narrow_voice_narrow);
    RUN_TEST(averaging_keeps_signals_bright);
    RUN_TEST(averaging_leaves_no_tail);
    RUN_TEST(averaging_keeps_a_weak_carrier_as_bright_as_before);
    RUN_TEST(averaging_leaves_few_specks);
    RUN_TEST(averaging_high_still_calms_the_noise);
    RUN_TEST(speech_is_not_taken_for_a_change_of_gain);
    RUN_TEST(keying_is_not_taken_for_a_change_of_gain);
    RUN_TEST(a_change_of_gain_is_followed_fast);
    RUN_TEST(without_cleaning_the_waterfall_is_that_of_before);
    RUN_TEST(cleaning_fades_noise_and_its_specks);
    RUN_TEST(cleaning_keeps_steady_tones);
    RUN_TEST(cleaning_leaves_the_sent_sound_alone);
    RUN_TEST(cleaning_passes_a_strong_dot_at_once);
    RUN_TEST(cleaning_leaves_weak_keying_above_the_noise);
    RUN_TEST(cleaning_begins_anew);
    RUN_TEST(cleaning_takes_silence);
    RUN_TEST(cleaning_goes_with_the_agc);
    RUN_TEST(cleaning_takes_the_long_rows);
    return UNITY_END();
}

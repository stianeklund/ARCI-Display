// The spectrum on its own: its settings, how it takes the noise, and how soon it is right after a change of gain.
#include <algorithm>
#include <array>
#include <cmath>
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
    std::array<int16_t, kFftPoints> fft{};
    std::unique_ptr<Spectrum> spectrum = std::make_unique<Spectrum>();
    std::mt19937 random{1};
    Sound sound;
    Look look;
    size_t samples = 0;
    size_t lines = 0;

    Scope(const Look &with, Sound of) : sound(std::move(of)), look(with) {
        spectrum->init(fft.data(), transform, nullptr);
        spectrum->set_scale(look.low_hz, look.high_hz);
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
        std::vector<double> sum(kBins, 0);
        size_t count = 0;
        play(seconds, [&] {
            for (size_t k = 0; k < kBins; ++k) {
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
    look.filter_low_hz = 200;
    look.filter_high_hz = 2800;
    look.tuning = tuning;
    return look;
}

// The number was taken with the code from before there were any settings
void the_defaults_give_the_lines_of_before() {
    auto spectrum = std::make_unique<Spectrum>();
    TEST_ASSERT_EQUAL_HEX64(0x2a1f9408e7cf9626ull, old_lines::hash(*spectrum));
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
    look.filter_low_hz = 450;
    look.filter_high_hz = 1800;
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
    cw.filter_low_hz = 450;
    cw.filter_high_hz = 950;
    same(cw);
    Look sidetone = ssb({.gain_db = 12});
    sidetone.transmit = true;
    same(sidetone);
    Look sent = sidetone;
    sent.source = Source::Sent;
    same(sent);
    Look unknown = ssb({.gain_db = 12});
    unknown.filter_low_hz = unknown.filter_high_hz = -1;
    same(unknown);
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
    RUN_TEST(speech_is_not_taken_for_a_change_of_gain);
    RUN_TEST(keying_is_not_taken_for_a_change_of_gain);
    RUN_TEST(a_change_of_gain_is_followed_fast);
    return UNITY_END();
}

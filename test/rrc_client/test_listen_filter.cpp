// The listening filter: its response, its ringing, and that nothing clicks, wraps or slows while it is changed
#include <algorithm>
#include <array>
#include <atomic>
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <random>
#include <span>
#include <thread>
#include <vector>

#include "listen_filter.h"
#include "unity.h"

using rrc::GainRamp;
using rrc::ListenFilter;

void setUp() {}
void tearDown() {}

namespace {

constexpr double kRate = 48000;
constexpr double kPi = std::numbers::pi;
constexpr size_t kBlock = 96;  // As the audio task has them

using Sound = std::vector<int16_t>;

struct Edges {
    uint16_t low, high;
};

size_t samples_of(double seconds) {
    return static_cast<size_t>(seconds * kRate + 0.5);
}

Sound tone(double hz, double amplitude, double seconds) {
    Sound sound(samples_of(seconds));
    for (size_t i = 0; i < sound.size(); ++i) {
        sound[i] = static_cast<int16_t>(std::lround(amplitude * std::sin(2 * kPi * hz * static_cast<double>(i) / kRate)));
    }
    return sound;
}

Sound noise(int amplitude, double seconds, uint32_t seed = 1) {
    std::mt19937 random(seed);
    std::uniform_int_distribution<int> value(-amplitude - 1, amplitude);
    Sound sound(samples_of(seconds));
    for (int16_t &sample : sound) {
        sample = static_cast<int16_t>(value(random));
    }
    return sound;
}

void run(ListenFilter &filter, Sound &sound) {
    for (size_t at = 0; at < sound.size(); at += kBlock) {
        filter.process(std::span(sound).subspan(at, std::min(kBlock, sound.size() - at)));
    }
}

double rms(const Sound &sound, size_t from, size_t to) {
    double sum = 0;
    for (size_t i = from; i < to; ++i) {
        sum += static_cast<double>(sound[i]) * sound[i];
    }
    return std::sqrt(sum / static_cast<double>(to - from));
}

int peak(const Sound &sound, size_t from = 0) {
    int most = 0;
    for (size_t i = from; i < sound.size(); ++i) {
        most = std::max(most, std::abs(static_cast<int>(sound[i])));
    }
    return most;
}

// Gain at one frequency in dB, once the filter has settled
double gain_db(const Edges &edges, double hz) {
    constexpr double kAmplitude = 24000;
    ListenFilter filter;
    TEST_ASSERT_TRUE(filter.set(edges.low, edges.high));
    Sound sound = tone(hz, kAmplitude, 1.5);
    run(filter, sound);
    const double out = rms(sound, samples_of(0.5), sound.size());
    return 20 * std::log10(std::max(out, 0.01) / (kAmplitude / std::numbers::sqrt2));
}

void only_edges_in_range_and_far_enough_apart_are_taken() {
    ListenFilter filter;
    TEST_ASSERT_TRUE(filter.set(50, 100));
    TEST_ASSERT_TRUE(filter.set(4950, 5000));
    TEST_ASSERT_TRUE(filter.set(50, 5000));
    TEST_ASSERT_FALSE(filter.set(49, 500));
    TEST_ASSERT_FALSE(filter.set(500, 5001));
    TEST_ASSERT_FALSE(filter.set(500, 549));
    TEST_ASSERT_FALSE(filter.set(800, 500));
    TEST_ASSERT_FALSE(filter.set(0, 0));
    TEST_ASSERT_FALSE(filter.set(65500, 30));
}

void a_refused_pair_changes_nothing() {
    ListenFilter filter, same;
    TEST_ASSERT_TRUE(filter.set(500, 800));
    TEST_ASSERT_TRUE(same.set(500, 800));
    Sound a = noise(8000, 0.3), b = a;
    run(filter, a);
    TEST_ASSERT_FALSE(filter.set(900, 100));
    run(same, b);
    TEST_ASSERT_EQUAL_INT16_ARRAY(b.data(), a.data(), a.size());
}

void off_leaves_every_sample_as_it_is() {
    ListenFilter filter;
    Sound sound = noise(32767, 1.0);
    sound[0] = INT16_MIN;
    sound[1] = INT16_MAX;
    const Sound before = sound;
    run(filter, sound);  // As at start
    TEST_ASSERT_EQUAL_INT16_ARRAY(before.data(), sound.data(), sound.size());

    TEST_ASSERT_TRUE(filter.set(500, 800));
    run(filter, sound);
    TEST_ASSERT_LESS_THAN(rms(before, 24000, 48000) / 4, rms(sound, 24000, 48000));
    filter.off();
    sound = before;
    run(filter, sound);
    const size_t faded = 480 + kBlock;  // The fade of 10 ms
    TEST_ASSERT_EQUAL_INT16_ARRAY(before.data() + faded, sound.data() + faded, sound.size() - faded);
}

// The narrow ones: -3 dB at the edges, flat within 1 dB over the inner 80 %, 40 dB down an octave outside
void the_response_has_its_edges_passband_and_stopband() {
    constexpr Edges kEdges[] = {{500, 800},   {575, 825}, {650, 750},   {675, 725},   {450, 950},
                                {200, 600},   {50, 100},  {1400, 1600}, {4950, 5000}, {2000, 2700}};
    printf("     edges   at low  at high  worst inner  octave below  octave above\n");
    for (const Edges &edges : kEdges) {
        const double width = edges.high - edges.low;
        const double low = gain_db(edges, edges.low);
        const double high = gain_db(edges, edges.high);
        double worst = 0, most = -100;
        for (int i = 0; i <= 16; ++i) {
            const double db = gain_db(edges, edges.low + width * (0.1 + 0.8 * i / 16));
            worst = std::min(worst, db);
            most = std::max(most, db);
        }
        const double below = gain_db(edges, edges.low / 2.0);
        const double above = gain_db(edges, edges.high * 2.0);
        printf("%4u-%-4u %8.2f %8.2f %12.2f %13.1f %13.1f\n", edges.low, edges.high, low, high, worst, below, above);
        TEST_ASSERT_DOUBLE_WITHIN(0.2, -3.01, low);
        TEST_ASSERT_DOUBLE_WITHIN(0.2, -3.01, high);
        TEST_ASSERT_TRUE(worst >= -1.0);
        TEST_ASSERT_TRUE(most <= 0.05);
        TEST_ASSERT_TRUE(below <= -40.0);
        TEST_ASSERT_TRUE(above <= -40.0);
    }
}

// The wide ones: within 1 dB from edge to edge, steep above, at least 30 dB down below two thirds of the low edge
void a_wide_filter_is_flat_to_its_edges_and_steep_outside() {
    constexpr Edges kEdges[] = {{300, 2700}, {300, 2400},  {100, 3000},  {200, 601},  {300, 3000},
                                {50, 5000},  {50, 151},    {50, 200},    {1000, 5000}, {1666, 5000}};
    printf("     edges  in the band  10 %% above  from 20 %% above  below 2/3 of low\n");
    for (const Edges &edges : kEdges) {
        double worst = 0, most = -100;
        for (int i = 0; i <= 80; ++i) {
            const double db = gain_db(edges, edges.low + (edges.high - edges.low) * (i / 80.0));
            worst = std::min(worst, db);
            most = std::max(most, db);
        }
        const double near = gain_db(edges, edges.high * 1.1);
        double above = -200, below = -200;
        for (double times = 1.2; times * edges.high < kRate / 2; times *= times < 1.6 ? 1.004 : 1.1) {
            above = std::max(above, gain_db(edges, edges.high * times));
        }
        for (double times = 2.0 / 3; times > 0.1; times -= 0.02) {
            below = std::max(below, gain_db(edges, edges.low * times));
        }
        printf("%4u-%-4u %5.2f..%5.2f %11.1f %16.1f %17.1f\n", edges.low, edges.high, worst, most, near, above, below);
        TEST_ASSERT_TRUE(worst >= -1.0);
        TEST_ASSERT_TRUE(most <= 0.05);
        TEST_ASSERT_TRUE(near <= -30.0);
        TEST_ASSERT_TRUE(above <= -55.0);
        TEST_ASSERT_TRUE(below <= -30.0);
    }
}

// From a single sample until the sound stays 40 and 60 dB below its peak
void a_click_dies_away_quickly_enough_in_a_wide_filter() {
    struct Case {
        Edges edges;
        double down40_ms, down60_ms;
    };
    constexpr Case kCases[] = {{{300, 2700}, 12, 22}, {{100, 3000}, 17, 50}, {{300, 1100}, 24, 42}};
    for (const Case &which : kCases) {
        ListenFilter filter;
        TEST_ASSERT_TRUE(filter.set(which.edges.low, which.edges.high));
        Sound quiet(samples_of(0.1));
        run(filter, quiet);  // The filter has faded in
        Sound sound(samples_of(0.5));
        sound[0] = 32000;
        run(filter, sound);
        const int most = peak(sound);
        size_t last40 = 0, last60 = 0;
        for (size_t i = 0; i < sound.size(); ++i) {
            if (std::abs(static_cast<int>(sound[i])) * 100 > most) {
                last40 = i;
            }
            if (std::abs(static_cast<int>(sound[i])) * 1000 > most) {
                last60 = i;
            }
        }
        const double ms40 = static_cast<double>(last40) * 1000 / kRate;
        const double ms60 = static_cast<double>(last60) * 1000 / kRate;
        printf("%u-%u after a click: 40 dB down after %.1f ms, 60 dB after %.1f ms\n", which.edges.low, which.edges.high,
               ms40, ms60);
        TEST_ASSERT_TRUE(ms40 <= which.down40_ms);
        TEST_ASSERT_TRUE(ms60 <= which.down60_ms);
    }
}

void a_cw_filter_of_250_hz_is_40_db_down_300_hz_from_its_edges() {
    const Edges edges{575, 825};
    const double below = gain_db(edges, 275);
    const double above = gain_db(edges, 1125);
    printf("575-825: %.1f dB at 275 Hz, %.1f dB at 1125 Hz\n", below, above);
    TEST_ASSERT_TRUE(below <= -40.0);
    TEST_ASSERT_TRUE(above <= -40.0);
}

// From the end of a dot of 700 Hz until the sound stays 40 dB below what it was
void a_dot_dies_away_quickly_enough() {
    struct Case {
        Edges edges;
        double limit_ms;
    };
    constexpr Case kCases[] = {{{650, 750}, 48}, {{575, 825}, 21}, {{450, 950}, 13}};
    for (const Case &which : kCases) {
        constexpr double kAmplitude = 24000, kDot = 0.2;
        ListenFilter filter;
        TEST_ASSERT_TRUE(filter.set(which.edges.low, which.edges.high));
        Sound quiet(samples_of(0.1));
        run(filter, quiet);  // The filter has faded in
        Sound sound = tone(700, kAmplitude, kDot);
        sound.resize(samples_of(kDot + 0.2));
        run(filter, sound);
        const size_t end = samples_of(kDot);
        size_t last = end;
        for (size_t i = end; i < sound.size(); ++i) {
            if (std::abs(static_cast<int>(sound[i])) > kAmplitude / 100) {
                last = i;
            }
        }
        size_t rise = 0;
        while (std::abs(static_cast<int>(sound[rise])) < kAmplitude / 2) {
            ++rise;
        }
        const double ms = static_cast<double>(last - end) * 1000 / kRate;
        printf("%u Hz wide: up to half after %.1f ms, 40 dB down %.1f ms after the dot\n",
               which.edges.high - which.edges.low, static_cast<double>(rise) * 1000 / kRate, ms);
        TEST_ASSERT_TRUE(ms <= which.limit_ms);
    }
}

// The largest second difference of a sound. A sine of amplitude a has a * w^2, w its step of phase; a jump by d adds d
int roughness(const Sound &sound, size_t from) {
    int most = 0;
    for (size_t i = from + 2; i < sound.size(); ++i) {
        most = std::max(most, std::abs(sound[i] - 2 * sound[i - 1] + sound[i - 2]));
    }
    return most;
}

constexpr double kSweepHz = 700;
constexpr double kSweepAmplitude = 16000;

// Changes the filter every 20 ms under a steady tone and holds the result against the tone itself. An edge that moves
// past the tone also turns its phase, which is why this is not 1: the limit is reached by a jump of 1.3 % of the tone
void sweep(const char *what, const std::vector<Edges> &steps) {
    ListenFilter filter;
    Sound sound = tone(kSweepHz, kSweepAmplitude, 0.02 * static_cast<double>(steps.size() + 10));
    const double w = 2 * kPi * kSweepHz / kRate;
    const int clean = static_cast<int>(kSweepAmplitude * w * w);
    for (size_t at = 0; at + kBlock <= sound.size(); at += kBlock) {
        const size_t piece = at / 960;
        if (at % 960 == 0 && piece >= 1 && piece <= steps.size()) {
            const Edges &edges = steps[piece - 1];
            if (edges.low == 0) {
                filter.off();
            } else {
                TEST_ASSERT_TRUE(filter.set(edges.low, edges.high));
            }
        }
        filter.process(std::span(sound).subspan(at, kBlock));
    }
    const int rough = roughness(sound, 0);
    printf("sweep %-28s second difference %4d (tone %d), peak %d (tone %d)\n", what, rough, clean, peak(sound),
           static_cast<int>(kSweepAmplitude));
    TEST_ASSERT_LESS_OR_EQUAL(clean * 5 / 2, rough);
    TEST_ASSERT_LESS_OR_EQUAL(static_cast<int>(kSweepAmplitude * 1.3), peak(sound));
}

std::vector<Edges> ramp(Edges from, Edges to, int count) {
    std::vector<Edges> steps;
    for (int i = 0; i <= count; ++i) {
        steps.push_back({static_cast<uint16_t>(from.low + (to.low - from.low) * i / count),
                         static_cast<uint16_t>(from.high + (to.high - from.high) * i / count)});
    }
    return steps;
}

std::vector<Edges> there_and_back(Edges a, Edges b, int count) {
    std::vector<Edges> steps = ramp(a, b, count);
    const std::vector<Edges> back = ramp(b, a, count);
    steps.insert(steps.end(), back.begin(), back.end());
    return steps;
}

void changing_the_edges_under_a_tone_makes_no_click() {
    sweep("50 Hz wide over the tone", there_and_back({400, 450}, {1000, 1050}, 60));
    sweep("250 Hz wide over the tone", there_and_back({300, 550}, {1200, 1450}, 90));
    sweep("250 Hz wide in coarse steps", there_and_back({300, 550}, {900, 1150}, 12));
    sweep("high edge of SSB", there_and_back({300, 3000}, {300, 750}, 45));
    sweep("low edge past the tone", there_and_back({100, 2400}, {900, 2400}, 40));
    sweep("across narrow and wide", there_and_back({300, 850}, {300, 950}, 10));
    sweep("steep high edge over the tone", there_and_back({100, 600}, {100, 1400}, 40));
    sweep("steep edge in coarse steps", there_and_back({100, 600}, {100, 1400}, 8));
    sweep("steep low edge over the tone", there_and_back({200, 3000}, {900, 3000}, 40));
    // Jumps, as a preset makes them, and on and off, also faster than one fade after the other
    std::vector<Edges> jumps;
    for (int i = 0; i < 8; ++i) {
        for (const Edges &edges : {Edges{650, 750}, Edges{300, 2400}, Edges{0, 0}, Edges{500, 800}, Edges{50, 5000},
                                   Edges{600, 850}, Edges{0, 0}, Edges{0, 0}, Edges{50, 750}}) {
            jumps.push_back(edges);
        }
    }
    sweep("jumps, on and off", jumps);
}

// From one filter to a far one and back, as with presets. Taken over at once, such a change clicks with up to a
// quarter of the tone; on its way there in steps it stays below 1 % of it
void a_jump_to_a_far_filter_makes_no_click() {
    constexpr double kHz = 400, kAmplitude = 16000;
    constexpr Edges kJumps[][2] = {{{150, 450}, {1000, 1300}}, {{300, 600}, {2000, 2300}},  {{200, 500}, {250, 550}},
                                   {{50, 500}, {1500, 5000}},  {{50, 1000}, {50, 5000}},    {{300, 2400}, {1200, 2400}},
                                   {{100, 3000}, {700, 900}},  {{1200, 2400}, {2000, 2500}},
                                   {{300, 2700}, {100, 600}},  {{50, 200}, {1000, 3400}}};
    for (const auto &jump : kJumps) {
        ListenFilter filter;
        TEST_ASSERT_TRUE(filter.set(jump[0].low, jump[0].high));
        Sound sound = tone(kHz, kAmplitude, 1.0);
        for (size_t at = 0; at + kBlock <= sound.size(); at += kBlock) {
            if (at >= 14400 && at % 2400 == 0) {
                const Edges &edges = jump[at / 2400 % 2];
                TEST_ASSERT_TRUE(filter.set(edges.low, edges.high));
            }
            filter.process(std::span(sound).subspan(at, kBlock));
        }
        const int rough = roughness(sound, 12000);
        printf("jumps %4u-%-4u / %4u-%-4u: second difference %3d\n", jump[0].low, jump[0].high, jump[1].low,
               jump[1].high, rough);
        TEST_ASSERT_LESS_OR_EQUAL(static_cast<int>(kAmplitude / 100), rough);
    }
}

// Far faster than any knob, over all of the range: nothing grows, and the filter is as it should be afterwards
void wild_changes_leave_it_stable() {
    ListenFilter filter;
    std::mt19937 random(7);
    const auto pick = [&random](int from, int to) { return std::uniform_int_distribution<int>(from, to)(random); };
    constexpr Edges kCorners[] = {{50, 100}, {4950, 5000}, {50, 5000}, {50, 150}, {1400, 1450}, {50, 151}};
    Sound sound = noise(4000, 20.0, 3);
    for (size_t at = 0; at + kBlock <= sound.size(); at += kBlock) {
        const int choice = pick(0, 9);
        if (choice == 0) {
            filter.off();
        } else if (choice <= 4) {
            const Edges &edges = kCorners[pick(0, 5)];
            TEST_ASSERT_TRUE(filter.set(edges.low, edges.high));
        } else {
            const auto low = static_cast<uint16_t>(pick(50, 4950));
            TEST_ASSERT_TRUE(filter.set(low, static_cast<uint16_t>(pick(low + 50, 5000))));
        }
        // Held for a while, so that some glides and fades are cut short and some end
        const size_t blocks = static_cast<size_t>(pick(1, 12));
        for (size_t i = 0; i < blocks && at + kBlock <= sound.size(); ++i, at += kBlock) {
            filter.process(std::span(sound).subspan(at, kBlock));
        }
        at -= kBlock;
    }
    printf("wild changes: peak %d from noise of 4000\n", peak(sound));
    TEST_ASSERT_LESS_THAN(12000, peak(sound));

    TEST_ASSERT_TRUE(filter.set(500, 800));
    Sound after = tone(650, 10000, 1.0);
    run(filter, after);
    TEST_ASSERT_DOUBLE_WITHIN(200, 10000 / std::numbers::sqrt2, rms(after, 24000, 48000));
}

void extreme_edges_work_from_silence_and_back() {
    constexpr Edges kEdges[] = {{50, 100}, {4950, 5000}, {50, 5000}};
    ListenFilter filter;
    for (const Edges &edges : {kEdges[0], kEdges[1], kEdges[2], kEdges[0], kEdges[1]}) {
        TEST_ASSERT_TRUE(filter.set(edges.low, edges.high));
        Sound sound = noise(32767, 1.0);
        run(filter, sound);
        TEST_ASSERT_GREATER_THAN(100, peak(sound, 24000));
        Sound quiet(samples_of(2.0));
        run(filter, quiet);
        TEST_ASSERT_EQUAL(0, peak(quiet, 48000));
    }
}

// What goes past full scale stays at it. Twice the sound at half the level, limited, is the same
void loud_sound_is_limited_and_never_wraps() {
    for (const Edges &edges : {Edges{500, 900}, Edges{300, 2400}, Edges{600, 800}}) {
        ListenFilter half, full;
        TEST_ASSERT_TRUE(half.set(edges.low, edges.high));
        TEST_ASSERT_TRUE(full.set(edges.low, edges.high));
        Sound square = tone(700, 1000, 1.0);
        for (int16_t &sample : square) {
            sample = sample >= 0 ? 16383 : -16383;
        }
        Sound loud = square;
        for (int16_t &sample : loud) {
            sample = static_cast<int16_t>(sample * 2);
        }
        run(half, square);
        run(full, loud);
        int limited = 0;
        for (size_t i = 0; i < loud.size(); ++i) {
            const int expected = std::clamp(2 * square[i], -32768, 32767);
            TEST_ASSERT_INT_WITHIN(3, expected, loud[i]);
            limited += loud[i] == 32767 || loud[i] == -32768;
        }
        TEST_ASSERT_GREATER_THAN(1000, limited);  // The fundamental of a square wave is 4 / pi of it
    }
    ListenFilter filter;
    TEST_ASSERT_TRUE(filter.set(50, 5000));
    Sound sound = noise(32767, 2.0);
    run(filter, sound);
    TEST_ASSERT_GREATER_THAN(1000, rms(sound, 24000, sound.size()));
}

// The states die away without ever becoming subnormal numbers, which the processor would flag as an underflow
void a_long_silence_stays_silent_and_costs_nothing_extra() {
    for (const Edges &edges : {Edges{50, 100}, Edges{600, 800}, Edges{300, 2400}, Edges{50, 5000}}) {
        ListenFilter filter;
        TEST_ASSERT_TRUE(filter.set(edges.low, edges.high));
        Sound sound = noise(20000, 0.5);
        run(filter, sound);
        std::feclearexcept(FE_ALL_EXCEPT);
        Sound quiet(samples_of(30.0));
        run(filter, quiet);
        TEST_ASSERT_EQUAL(0, std::fetestexcept(FE_UNDERFLOW));
        TEST_ASSERT_EQUAL(0, peak(quiet, 48000));
        Sound again = tone((edges.low + edges.high) / 2.0, 10000, 1.0);
        run(filter, again);
        TEST_ASSERT_GREATER_THAN(5000, rms(again, 24000, again.size()));
    }
}

// Another task sets while the audio task runs: every change arrives whole, and the last one holds
void changes_from_another_task_arrive_whole() {
    const auto filter = std::make_unique<ListenFilter>();
    std::atomic<bool> stop{false};
    std::thread writer([&] {
        std::mt19937 random(11);
        while (!stop.load()) {
            const auto low = static_cast<uint16_t>(std::uniform_int_distribution<int>(500, 700)(random));
            (void)filter->set(low, static_cast<uint16_t>(low + 300));
        }
    });
    Sound sound = tone(750, 10000, 20.0);
    run(*filter, sound);
    stop = true;
    writer.join();
    TEST_ASSERT_LESS_THAN(13000, peak(sound));
    TEST_ASSERT_TRUE(filter->set(2000, 2500));
    Sound after = tone(750, 10000, 1.0);
    run(*filter, after);
    TEST_ASSERT_LESS_THAN(100.0, rms(after, 24000, 48000));
}

// The pieces the sound comes in make no difference to a filter that stays
void the_size_of_the_blocks_does_not_matter() {
    ListenFilter whole, pieces;
    TEST_ASSERT_TRUE(whole.set(500, 800));
    TEST_ASSERT_TRUE(pieces.set(500, 800));
    Sound a = noise(10000, 0.5), b = a;
    run(whole, a);
    for (size_t at = 0; at < b.size(); at += 12) {
        pieces.process(std::span(b).subspan(at, std::min<size_t>(12, b.size() - at)));
    }
    TEST_ASSERT_EQUAL_INT16_ARRAY(a.data(), b.data(), a.size());
}

// What play() gives: the speaker's sound and the PC's
struct Played {
    Sound speaker, pc;
};

GainRamp volume_of(int32_t gain) {
    GainRamp volume;
    volume.set(gain);
    return volume;
}

Played play(ListenFilter &filter, const Sound &sound, int32_t gain = rrc::kUnityGain) {
    Played played{sound, Sound(sound.size())};
    const GainRamp volume = volume_of(gain);
    for (size_t at = 0; at < sound.size(); at += kBlock) {
        const size_t count = std::min(kBlock, sound.size() - at);
        filter.play(std::span(played.speaker).subspan(at, count), std::span(played.pc).subspan(at, count), volume);
    }
    return played;
}

Sound at_volume(Sound sound, int32_t gain) {
    for (int16_t &sample : sound) {
        sample = static_cast<int16_t>(sample * gain >> 15);
    }
    return sound;
}

void same(const Sound &expected, const Sound &sound) {
    TEST_ASSERT_EQUAL(expected.size(), sound.size());
    TEST_ASSERT_EQUAL_INT16_ARRAY(expected.data(), sound.data(), sound.size());
}

void without_a_filter_play_only_sets_the_volume() {
    Sound sound = noise(32767, 0.2);
    sound[0] = INT16_MIN;
    sound[1] = INT16_MAX;
    for (const bool speaker : {false, true}) {
        for (const bool pc : {false, true}) {
            for (const int32_t gain : {0, 1234, 16384, rrc::kUnityGain}) {
                ListenFilter filter;
                filter.set_outputs(speaker, pc);
                const Played played = play(filter, sound, gain);
                same(at_volume(sound, gain), played.speaker);
                same(sound, played.pc);
            }
        }
    }
}

// At unity volume, to the bit what the filter alone gives, also while it comes on, changes and goes
void at_unity_volume_play_is_the_filter_alone() {
    ListenFilter alone, both;
    both.set_outputs(true, true);
    Sound sound = noise(20000, 0.3);
    for (const Edges &edges : {Edges{500, 800}, Edges{600, 900}, Edges{300, 2400}, Edges{0, 0}, Edges{650, 750}}) {
        if (edges.low == 0) {
            alone.off();
            both.off();
        } else {
            TEST_ASSERT_TRUE(alone.set(edges.low, edges.high));
            TEST_ASSERT_TRUE(both.set(edges.low, edges.high));
        }
        Sound filtered = sound;
        run(alone, filtered);
        const Played played = play(both, sound);
        same(filtered, played.speaker);
        same(filtered, played.pc);
    }
}

// The filter is before the volume: the PC hears the same at any volume, and the speaker differs from a filter after the
// volume only in the rounding
void the_volume_comes_after_the_filter() {
    // Full scale and square: the fundamental that the filter leaves of it is past full scale
    Sound square = tone(700, 32767, 0.3);
    for (int16_t &sample : square) {
        sample = sample >= 0 ? 32767 : -32767;
    }
    int most = 0;
    for (const Edges &edges : {Edges{500, 800}, Edges{300, 3000}, Edges{50, 5000}, Edges{650, 750}}) {
        for (int step = 0; step <= rrc::kVolumeSteps; ++step) {
            const int32_t gain = rrc::volume_gain(static_cast<uint8_t>(step));
            for (const Sound &sound : {noise(32767, 0.3, 5), noise(300, 0.3, 6), tone(700, 32767, 0.3), square}) {
                ListenFilter before, after, unity;
                TEST_ASSERT_TRUE(before.set(edges.low, edges.high));
                TEST_ASSERT_TRUE(after.set(edges.low, edges.high));
                TEST_ASSERT_TRUE(unity.set(edges.low, edges.high));
                before.set_outputs(true, true);
                const Played played = play(before, sound, gain);
                Sound old = at_volume(sound, gain);  // Volume first, as it was
                run(after, old);
                Sound filtered = sound;
                run(unity, filtered);
                same(filtered, played.pc);
                for (size_t i = 0; i < sound.size(); ++i) {
                    most = std::max(most, std::abs(played.speaker[i] - old[i]));
                }
            }
        }
    }
    printf("filter before the volume instead of after it: at most %d apart\n", most);
    TEST_ASSERT_LESS_OR_EQUAL(2, most);
}

void an_output_that_is_wide_gets_every_sample_as_it_is() {
    const Sound sound = noise(32767, 0.5);
    ListenFilter filter, alone;
    TEST_ASSERT_TRUE(filter.set(500, 800));
    TEST_ASSERT_TRUE(alone.set(500, 800));
    Sound filtered = sound;
    run(alone, filtered);
    const Played speaker = play(filter, sound, 16384);  // As at start
    same(sound, speaker.pc);
    TEST_ASSERT_LESS_THAN(rms(sound, 0, sound.size()) / 4, rms(speaker.speaker, 4800, sound.size()));

    ListenFilter other;
    TEST_ASSERT_TRUE(other.set(500, 800));
    other.set_outputs(false, true);
    const Played pc = play(other, sound, 16384);
    same(at_volume(sound, 16384), pc.speaker);
    same(filtered, pc.pc);
}

// An output that joins the other one fades over at once. One that starts the filter waits until it has built up
void an_output_fades_to_a_running_filter_and_waits_for_a_new_one() {
    ListenFilter filter;
    TEST_ASSERT_TRUE(filter.set(500, 800));
    const Sound sound = tone(1500, 10000, 0.2);
    (void)play(filter, sound);
    filter.set_outputs(true, true);
    const Played joined = play(filter, sound);
    TEST_ASSERT_GREATER_THAN(6000, rms(joined.pc, 0, 96));
    TEST_ASSERT_LESS_THAN(100.0, rms(joined.pc, 480 + 96, 960));

    filter.set_outputs(false, false);
    const Played left = play(filter, sound);
    same(Sound(sound.begin() + 480, sound.end()), Sound(left.speaker.begin() + 480, left.speaker.end()));

    filter.set_outputs(true, false);
    const Played fresh = play(filter, sound);
    same(Sound(sound.begin(), sound.begin() + 960), Sound(fresh.speaker.begin(), fresh.speaker.begin() + 960));
    TEST_ASSERT_LESS_THAN(100.0, rms(fresh.speaker, 960 + 480 + 96, sound.size()));
    same(sound, fresh.pc);
}

// However often and however fast the outputs change, also in the middle of a fade: no step larger than the tone's own
void changing_the_outputs_under_a_tone_makes_no_click() {
    constexpr double kAmplitude = 16000;
    for (const double hz : {650.0, 1500.0}) {
        ListenFilter filter;
        TEST_ASSERT_TRUE(filter.set(500, 800));
        std::mt19937 random(3);
        Sound speaker = tone(hz, kAmplitude, 4.0), pc(speaker.size());
        const GainRamp volume;
        const size_t settled = 4800;
        for (size_t at = 0; at + kBlock <= speaker.size(); at += kBlock) {
            if (at >= settled && std::uniform_int_distribution<int>(0, 7)(random) == 0) {
                filter.set_outputs(random() % 2 != 0, random() % 2 != 0);
            }
            filter.play(std::span(speaker).subspan(at, kBlock), std::span(pc).subspan(at, kBlock), volume);
        }
        const int step = static_cast<int>(kAmplitude * 2 * kPi * hz / kRate);
        for (const Sound *sound : {&speaker, &pc}) {
            int most = 0;
            for (size_t i = settled + 1; i < sound->size(); ++i) {
                most = std::max(most, std::abs((*sound)[i] - (*sound)[i - 1]));
            }
            printf("%4.0f Hz while the outputs change: largest step %d, the tone's own %d\n", hz, most, step);
            TEST_ASSERT_LESS_OR_EQUAL(step * 11 / 10, most);
        }
    }
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(only_edges_in_range_and_far_enough_apart_are_taken);
    RUN_TEST(a_refused_pair_changes_nothing);
    RUN_TEST(off_leaves_every_sample_as_it_is);
    RUN_TEST(the_response_has_its_edges_passband_and_stopband);
    RUN_TEST(a_wide_filter_is_flat_to_its_edges_and_steep_outside);
    RUN_TEST(a_click_dies_away_quickly_enough_in_a_wide_filter);
    RUN_TEST(a_cw_filter_of_250_hz_is_40_db_down_300_hz_from_its_edges);
    RUN_TEST(a_dot_dies_away_quickly_enough);
    RUN_TEST(changing_the_edges_under_a_tone_makes_no_click);
    RUN_TEST(a_jump_to_a_far_filter_makes_no_click);
    RUN_TEST(wild_changes_leave_it_stable);
    RUN_TEST(extreme_edges_work_from_silence_and_back);
    RUN_TEST(loud_sound_is_limited_and_never_wraps);
    RUN_TEST(a_long_silence_stays_silent_and_costs_nothing_extra);
    RUN_TEST(changes_from_another_task_arrive_whole);
    RUN_TEST(the_size_of_the_blocks_does_not_matter);
    RUN_TEST(without_a_filter_play_only_sets_the_volume);
    RUN_TEST(at_unity_volume_play_is_the_filter_alone);
    RUN_TEST(the_volume_comes_after_the_filter);
    RUN_TEST(an_output_that_is_wide_gets_every_sample_as_it_is);
    RUN_TEST(an_output_fades_to_a_running_filter_and_waits_for_a_new_one);
    RUN_TEST(changing_the_outputs_under_a_tone_makes_no_click);
    return UNITY_END();
}

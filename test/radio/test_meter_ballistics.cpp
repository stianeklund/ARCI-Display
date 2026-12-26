#include <cstdint>
#include <initializer_list>

#include "meter_ballistics.h"
#include "unity.h"

namespace {

using radio::MeterBallistics;
using radio::Reading;

constexpr uint32_t kTick = MeterBallistics::kTickMs;

// The meters with a clock. One tick is one frame on the screen
struct Rig {
    MeterBallistics meters;
    uint32_t now = 5000;

    void tick(int count = 1) {
        for (int i = 0; i < count; i++) {
            now += kTick;
            if (!meters.idle()) meters.tick(now);  // As the timer of the screen, which sleeps when nothing moves
        }
    }
    void run_ms(uint32_t ms) { tick(static_cast<int>(ms / kTick)); }
    void show(Reading reading, int dots) {
        meters.sample(reading, dots);
        tick();
    }
    int bar() const { return meters.dots().signal_or_power; }
    int peak() const { return meters.dots().peak; }
    int swr() const { return meters.dots().swr; }
    int alc() const { return meters.dots().alc; }
    bool high_swr() const { return meters.fractions().high_swr; }
};

Rig transmitting(MeterBallistics::Options options = {}) {
    Rig rig;
    rig.meters.set_options(options);
    rig.meters.set_transmit(true);
    return rig;
}

// Expected values below come from the meter code of the old screen

void test_signal_rises_fast() {
    Rig rig;
    rig.meters.sample(Reading::Signal, 20);
    for (const int expected : {10, 15, 18, 19, 19, 20, 20}) {
        rig.tick();
        TEST_ASSERT_EQUAL_INT(expected, rig.bar());
    }
}

void test_signal_falls_slowly_and_reaches_the_sample() {
    Rig rig;
    rig.meters.sample(Reading::Signal, 20);
    rig.tick(20);
    rig.meters.sample(Reading::Signal, 0);
    for (const int expected : {18, 15, 13, 12, 10, 9, 8, 7}) {
        rig.tick();
        TEST_ASSERT_EQUAL_INT(expected, rig.bar());
    }
    rig.run_ms(1500);
    TEST_ASSERT_EQUAL_INT(0, rig.bar());
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().signal);
}

void test_signal_without_smoothing_follows_at_once() {
    Rig rig;
    rig.meters.set_options({.smoothing = false});
    rig.show(Reading::Signal, 20);
    TEST_ASSERT_EQUAL_INT(20, rig.bar());
    rig.show(Reading::Signal, 3);
    TEST_ASSERT_EQUAL_INT(3, rig.bar());
}

void test_power_is_never_smoothed() {
    Rig rig = transmitting({.smoothing = true});
    rig.show(Reading::Power, 24);
    TEST_ASSERT_EQUAL_INT(24, rig.bar());
    rig.show(Reading::Power, 2);
    TEST_ASSERT_EQUAL_INT(2, rig.bar());
}

void test_samples_outside_the_scale_are_limited() {
    Rig rig = transmitting();
    rig.show(Reading::Power, 9999);
    TEST_ASSERT_EQUAL_INT(30, rig.bar());
    TEST_ASSERT_EQUAL_FLOAT(1, rig.meters.fractions().power);
    rig.show(Reading::Power, -5);
    TEST_ASSERT_EQUAL_INT(0, rig.bar());
}

void test_fractions_go_to_the_meter_that_is_shown() {
    Rig rig;
    rig.meters.set_options({.smoothing = false, .peak_hold = true});
    rig.show(Reading::Signal, 15);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, rig.meters.fractions().signal);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, rig.meters.fractions().signal_peak);
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().power);
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().power_peak);

    rig.meters.set_transmit(true);
    rig.meters.sample(Reading::Alc, 21);
    rig.meters.sample(Reading::Compression, 12);
    rig.meters.sample(Reading::Swr, 6);
    rig.show(Reading::Power, 18);
    rig.tick();  // More than all bars may move in one tick
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().signal);
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().signal_peak);
    TEST_ASSERT_EQUAL_FLOAT(0.6f, rig.meters.fractions().power);
    TEST_ASSERT_EQUAL_FLOAT(0.6f, rig.meters.fractions().power_peak);
    TEST_ASSERT_EQUAL_FLOAT(0.7f, rig.meters.fractions().alc);
    TEST_ASSERT_EQUAL_FLOAT(0.4f, rig.meters.fractions().compression);
    TEST_ASSERT_EQUAL_FLOAT(0.2f, rig.meters.fractions().swr);
}

void test_peak_stays_and_falls_one_dot_for_each_interval() {
    Rig rig;
    rig.meters.set_options({.smoothing = false, .peak_hold = true, .peak_interval_ms = 10 * kTick});
    rig.show(Reading::Signal, 20);
    rig.meters.sample(Reading::Signal, 5);
    rig.tick(10);
    TEST_ASSERT_EQUAL_INT(5, rig.bar());
    TEST_ASSERT_EQUAL_INT(20, rig.peak());
    rig.tick();
    TEST_ASSERT_EQUAL_INT(19, rig.peak());
    rig.tick(10);
    TEST_ASSERT_EQUAL_INT(18, rig.peak());
    rig.tick(500);
    TEST_ASSERT_EQUAL_INT(5, rig.peak());
}

void test_peak_keeps_falling_when_the_clock_wraps() {
    Rig rig;
    rig.now = UINT32_MAX - 3 * kTick;
    rig.meters.set_options({.smoothing = false, .peak_hold = true, .peak_interval_ms = 10 * kTick});
    rig.show(Reading::Signal, 20);
    rig.meters.sample(Reading::Signal, 0);
    rig.tick(10);
    TEST_ASSERT_EQUAL_INT(20, rig.peak());
    rig.tick();
    TEST_ASSERT_EQUAL_INT(19, rig.peak());
}

void test_no_peak_without_peak_hold() {
    Rig rig;
    rig.meters.set_options({.smoothing = false, .peak_hold = true});
    rig.show(Reading::Signal, 20);
    rig.show(Reading::Signal, 0);
    rig.meters.set_options({.smoothing = false, .peak_hold = false});
    rig.tick();
    TEST_ASSERT_EQUAL_INT(0, rig.peak());
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().signal_peak);
}

void test_impossible_peak_interval_keeps_the_previous_one() {
    for (const uint32_t wrong : {0u, 9u, 1001u}) {
        Rig rig;
        rig.meters.set_options({.smoothing = false, .peak_hold = true, .peak_interval_ms = 10 * kTick});
        rig.meters.set_options({.smoothing = false, .peak_hold = true, .peak_interval_ms = wrong});
        rig.show(Reading::Signal, 20);
        rig.meters.sample(Reading::Signal, 0);
        rig.tick(10);
        TEST_ASSERT_EQUAL_INT(20, rig.peak());
        rig.tick();
        TEST_ASSERT_EQUAL_INT(19, rig.peak());
    }
}

void test_pep_mark_shows_a_peak_shorter_than_a_frame() {
    Rig rig = transmitting({.peak_hold = true, .pep = true});
    rig.meters.sample(Reading::Power, 25);
    rig.show(Reading::Power, 8);
    TEST_ASSERT_EQUAL_INT(8, rig.bar());
    TEST_ASSERT_EQUAL_INT(25, rig.peak());
}

void test_pep_mark_falls_during_a_pause() {
    Rig rig = transmitting({.peak_hold = true, .pep = true, .peak_interval_ms = 10 * kTick});
    rig.show(Reading::Power, 25);
    rig.show(Reading::Power, 0);
    TEST_ASSERT_EQUAL_INT(25, rig.peak());
    rig.tick(10);
    TEST_ASSERT_EQUAL_INT(24, rig.peak());
    rig.tick(300);
    TEST_ASSERT_EQUAL_INT(0, rig.peak());
}

void test_without_pep_the_mark_is_the_peak_of_the_bar() {
    Rig rig = transmitting({.peak_hold = true, .pep = false});
    rig.meters.sample(Reading::Power, 25);
    rig.show(Reading::Power, 8);
    TEST_ASSERT_EQUAL_INT(8, rig.peak());
}

void test_no_pep_mark_without_peak_hold() {
    Rig rig = transmitting({.peak_hold = false, .pep = true});
    rig.show(Reading::Power, 25);
    TEST_ASSERT_EQUAL_INT(0, rig.peak());
}

// Fault: ALC and COMP stopped halfway, because they only fell when a message came
void test_alc_and_compression_fall_to_the_last_value_without_more_messages() {
    Rig rig = transmitting();
    rig.meters.sample(Reading::Alc, 20);
    rig.meters.sample(Reading::Compression, 24);
    rig.tick(2);  // More than all bars may move in one tick
    TEST_ASSERT_EQUAL_INT(20, rig.alc());
    TEST_ASSERT_EQUAL_INT(24, rig.meters.dots().compression);

    rig.meters.sample(Reading::Alc, 0);
    rig.meters.sample(Reading::Compression, 4);
    rig.tick(3);
    TEST_ASSERT_EQUAL_INT(15, rig.alc());  // A quarter of the way, as one step before
    TEST_ASSERT_EQUAL_INT(19, rig.meters.dots().compression);
    rig.run_ms(3000);
    TEST_ASSERT_EQUAL_INT(0, rig.alc());
    TEST_ASSERT_EQUAL_FLOAT(0, rig.meters.fractions().alc);
    TEST_ASSERT_EQUAL_INT(4, rig.meters.dots().compression);
}

// ARCI sends a meter value only when it changes, so silence means "the same"
void test_a_steady_value_stays() {
    Rig rig = transmitting();
    rig.meters.sample(Reading::Alc, 12);
    rig.meters.sample(Reading::Swr, 18);
    rig.show(Reading::Power, 30);
    rig.run_ms(20000);
    TEST_ASSERT_EQUAL_INT(12, rig.alc());
    TEST_ASSERT_EQUAL_INT(18, rig.swr());
    TEST_ASSERT_TRUE(rig.high_swr());
    TEST_ASSERT_EQUAL_INT(30, rig.bar());
}

void test_swr_follows_at_once_and_keeps_one_dot() {
    Rig rig = transmitting();
    rig.show(Reading::Swr, 0);
    TEST_ASSERT_EQUAL_INT(0, rig.swr());
    rig.show(Reading::Swr, 9);
    TEST_ASSERT_EQUAL_INT(9, rig.swr());
    rig.show(Reading::Swr, 0);
    TEST_ASSERT_EQUAL_INT(1, rig.swr());

    rig.meters.set_transmit(false);
    rig.meters.set_transmit(true);
    rig.show(Reading::Swr, 0);
    TEST_ASSERT_EQUAL_INT(0, rig.swr());
}

// With one large meter all bars at once are too much to draw in one frame
void test_large_jumps_are_spread_over_ticks() {
    Rig rig = transmitting();
    int before[4] = {};
    bool on = false;
    for (int i = 0; i < 40; i++) {
        if (i % 4 == 0) {
            on = !on;
            for (const Reading reading : {Reading::Power, Reading::Alc, Reading::Compression, Reading::Swr}) {
                rig.meters.sample(reading, on ? 30 : 0);
            }
        }
        rig.tick();
        const auto dots = rig.meters.dots();
        const int now[] = {dots.signal_or_power, dots.alc, dots.compression, dots.swr};
        int moved = 0;
        for (int bar = 0; bar < 4; bar++) {
            moved += now[bar] > before[bar] ? now[bar] - before[bar] : before[bar] - now[bar];
            before[bar] = now[bar];
        }
        TEST_ASSERT_LESS_OR_EQUAL_INT(MeterBallistics::kMostDotsInTick, moved);
        if (on && i % 4 == 3) {
            for (const int bar : now) TEST_ASSERT_EQUAL_INT(30, bar);
        }
    }
}

// Every bar gets its turn, also when power never rests
void test_no_bar_waits_for_ever() {
    Rig rig = transmitting();
    rig.meters.sample(Reading::Alc, 30);
    rig.meters.sample(Reading::Compression, 30);
    rig.meters.sample(Reading::Swr, 30);
    for (int i = 0; i < 6; i++) rig.show(Reading::Power, i % 2 == 0 ? 30 : 0);
    TEST_ASSERT_EQUAL_INT(30, rig.alc());
    TEST_ASSERT_EQUAL_INT(30, rig.meters.dots().compression);
    TEST_ASSERT_EQUAL_INT(30, rig.swr());
}

// While something else on the screen moves as well
void test_a_busy_screen_gets_smaller_steps() {
    constexpr int kMost = MeterBallistics::kMostDotsWhenBusy;
    Rig rig = transmitting();
    rig.meters.set_busy(true);
    rig.meters.sample(Reading::Power, 30);
    for (const int expected : {kMost, 2 * kMost, 3 * kMost, 30}) {
        rig.tick();
        TEST_ASSERT_EQUAL_INT(expected, rig.bar());
    }
    for (const Reading reading : {Reading::Alc, Reading::Compression, Reading::Swr}) rig.meters.sample(reading, 30);
    for (int before = 30, i = 0; i < 12; i++) {  // Four for each
        rig.tick();
        const auto dots = rig.meters.dots();
        const int now = dots.signal_or_power + dots.alc + dots.compression + dots.swr;
        TEST_ASSERT_LESS_OR_EQUAL_INT(kMost, now - before);
        before = now;
    }
    for (const int bar : {rig.alc(), rig.swr(), rig.meters.dots().compression}) TEST_ASSERT_EQUAL_INT(30, bar);

    rig.meters.set_busy(false);
    rig.show(Reading::Power, 30);
    TEST_ASSERT_EQUAL_INT(30, rig.bar());
}

// High SWR is shown in the same tick, also when its bar waits
void test_high_swr_does_not_wait() {
    Rig rig = transmitting();
    rig.meters.sample(Reading::Power, 30);
    rig.show(Reading::Swr, 30);
    TEST_ASSERT_EQUAL_INT(0, rig.swr());
    TEST_ASSERT_TRUE(rig.high_swr());
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.tick();
    TEST_ASSERT_EQUAL_INT(30, rig.swr());
}

void test_swr_of_3_is_not_high_yet() {
    Rig rig = transmitting();
    rig.show(Reading::Swr, 15);
    TEST_ASSERT_FALSE(rig.high_swr());
    rig.show(Reading::Swr, 16);
    TEST_ASSERT_TRUE(rig.high_swr());
}

void test_high_swr_stays_between_words() {
    Rig rig = transmitting();
    rig.show(Reading::Swr, 20);
    rig.run_ms(5000);
    rig.now = UINT32_MAX - 1000;  // The clock wraps during the two seconds
    rig.tick();
    rig.show(Reading::Swr, 0);
    rig.run_ms(1900);
    TEST_ASSERT_TRUE(rig.high_swr());
    rig.run_ms(200);
    TEST_ASSERT_FALSE(rig.high_swr());
}

void test_short_high_swr_is_not_missed() {
    Rig rig = transmitting();
    rig.meters.sample(Reading::Swr, 20);
    rig.show(Reading::Swr, 5);
    TEST_ASSERT_TRUE(rig.high_swr());
}

void test_high_swr_ends_with_the_transmission() {
    Rig rig = transmitting();
    rig.show(Reading::Swr, 20);
    rig.meters.set_transmit(false);
    TEST_ASSERT_FALSE(rig.high_swr());
}

void test_every_meter_starts_from_zero_after_a_switch() {
    for (const bool to_transmit : {true, false}) {
        Rig rig;
        rig.meters.set_options({.peak_hold = true});
        rig.meters.set_transmit(!to_transmit);
        rig.meters.sample(to_transmit ? Reading::Signal : Reading::Power, 25);
        rig.meters.sample(Reading::Alc, 25);
        rig.meters.sample(Reading::Compression, 25);
        rig.meters.sample(Reading::Swr, 25);
        rig.tick(10);

        rig.meters.set_transmit(to_transmit);
        for (int i = 0; i < 2; i++) {
            const auto dots = rig.meters.dots();
            TEST_ASSERT_EQUAL_INT(0, dots.signal_or_power);
            TEST_ASSERT_EQUAL_INT(0, dots.peak);
            TEST_ASSERT_EQUAL_INT(0, dots.alc);
            TEST_ASSERT_EQUAL_INT(0, dots.compression);
            TEST_ASSERT_EQUAL_INT(0, dots.swr);
            rig.tick();
        }
    }
}

void test_repeated_transmit_message_does_not_restart_the_meters() {
    Rig rig = transmitting();
    rig.show(Reading::Power, 20);
    rig.meters.set_transmit(true);
    rig.tick();
    TEST_ASSERT_EQUAL_INT(20, rig.bar());
}

void test_late_samples_from_the_other_side_are_ignored() {
    Rig rig;
    rig.meters.set_options({.peak_hold = true});
    rig.meters.sample(Reading::Alc, 20);
    rig.meters.sample(Reading::Compression, 20);
    rig.meters.sample(Reading::Swr, 20);
    rig.show(Reading::Power, 30);
    TEST_ASSERT_EQUAL_INT(0, rig.bar());
    TEST_ASSERT_EQUAL_INT(0, rig.alc());
    TEST_ASSERT_EQUAL_INT(0, rig.meters.dots().compression);
    TEST_ASSERT_EQUAL_INT(0, rig.swr());
    TEST_ASSERT_FALSE(rig.high_swr());

    rig.meters.set_transmit(true);
    rig.show(Reading::Signal, 30);
    TEST_ASSERT_EQUAL_INT(0, rig.bar());
    TEST_ASSERT_EQUAL_INT(0, rig.peak());
    TEST_ASSERT_EQUAL_INT(0, rig.swr());
}

void test_clear_empties_the_meters_when_the_link_is_lost() {
    Rig rig;
    rig.meters.set_options({.peak_hold = true});
    rig.meters.sample(Reading::Signal, 25);
    rig.tick(10);
    rig.meters.clear();
    rig.tick();
    TEST_ASSERT_EQUAL_INT(0, rig.bar());
    TEST_ASSERT_EQUAL_INT(0, rig.peak());
}

void test_idle_when_nothing_moves() {
    Rig rig;
    rig.meters.set_options({.peak_hold = true});
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.tick();
    TEST_ASSERT_TRUE(rig.meters.idle());

    rig.meters.sample(Reading::Signal, 20);
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.tick();
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.run_ms(2000);
    TEST_ASSERT_TRUE(rig.meters.idle());

    // The peak still has to fall when the bar has stopped
    rig.meters.set_options({.smoothing = false, .peak_hold = true});
    rig.show(Reading::Signal, 0);
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.run_ms(5000);
    TEST_ASSERT_TRUE(rig.meters.idle());
}

// The timer is off while the meters are idle: a switch must still be drawn once
void test_a_switch_or_clear_asks_for_a_tick() {
    Rig rig;
    rig.meters.sample(Reading::Signal, 20);
    rig.run_ms(2000);
    TEST_ASSERT_TRUE(rig.meters.idle());
    rig.meters.set_transmit(true);
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.tick();
    TEST_ASSERT_TRUE(rig.meters.idle());
    rig.meters.clear();
    TEST_ASSERT_FALSE(rig.meters.idle());
}

void test_not_idle_until_high_swr_is_over() {
    Rig rig = transmitting();
    rig.show(Reading::Swr, 20);
    rig.show(Reading::Swr, 2);
    TEST_ASSERT_FALSE(rig.meters.idle());
    rig.run_ms(2100);
    TEST_ASSERT_TRUE(rig.meters.idle());
}

// Fault: the time counted from the last movement, so after a steady signal the mark fell at once
void test_peak_waits_when_a_steady_signal_drops() {
    Rig rig;
    rig.meters.set_options({.smoothing = false, .peak_hold = true, .peak_interval_ms = 1000});
    rig.show(Reading::Signal, 20);
    rig.run_ms(11000);
    rig.show(Reading::Signal, 5);
    rig.run_ms(900);
    TEST_ASSERT_EQUAL_INT(20, rig.peak());
    rig.run_ms(150);
    TEST_ASSERT_EQUAL_INT(19, rig.peak());
}

void test_switching_peak_hold_off_removes_the_mark() {
    Rig rig;
    rig.meters.set_options({.smoothing = false, .peak_hold = true});
    rig.show(Reading::Signal, 20);
    rig.run_ms(5000);
    TEST_ASSERT_EQUAL_INT(20, rig.peak());
    rig.meters.set_options({.smoothing = false, .peak_hold = false});
    rig.tick();
    TEST_ASSERT_EQUAL_INT(0, rig.peak());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_signal_rises_fast);
    RUN_TEST(test_signal_falls_slowly_and_reaches_the_sample);
    RUN_TEST(test_signal_without_smoothing_follows_at_once);
    RUN_TEST(test_power_is_never_smoothed);
    RUN_TEST(test_samples_outside_the_scale_are_limited);
    RUN_TEST(test_fractions_go_to_the_meter_that_is_shown);
    RUN_TEST(test_peak_stays_and_falls_one_dot_for_each_interval);
    RUN_TEST(test_peak_keeps_falling_when_the_clock_wraps);
    RUN_TEST(test_no_peak_without_peak_hold);
    RUN_TEST(test_impossible_peak_interval_keeps_the_previous_one);
    RUN_TEST(test_pep_mark_shows_a_peak_shorter_than_a_frame);
    RUN_TEST(test_pep_mark_falls_during_a_pause);
    RUN_TEST(test_without_pep_the_mark_is_the_peak_of_the_bar);
    RUN_TEST(test_no_pep_mark_without_peak_hold);
    RUN_TEST(test_alc_and_compression_fall_to_the_last_value_without_more_messages);
    RUN_TEST(test_a_steady_value_stays);
    RUN_TEST(test_swr_follows_at_once_and_keeps_one_dot);
    RUN_TEST(test_large_jumps_are_spread_over_ticks);
    RUN_TEST(test_no_bar_waits_for_ever);
    RUN_TEST(test_a_busy_screen_gets_smaller_steps);
    RUN_TEST(test_high_swr_does_not_wait);
    RUN_TEST(test_swr_of_3_is_not_high_yet);
    RUN_TEST(test_high_swr_stays_between_words);
    RUN_TEST(test_short_high_swr_is_not_missed);
    RUN_TEST(test_high_swr_ends_with_the_transmission);
    RUN_TEST(test_every_meter_starts_from_zero_after_a_switch);
    RUN_TEST(test_repeated_transmit_message_does_not_restart_the_meters);
    RUN_TEST(test_late_samples_from_the_other_side_are_ignored);
    RUN_TEST(test_clear_empties_the_meters_when_the_link_is_lost);
    RUN_TEST(test_idle_when_nothing_moves);
    RUN_TEST(test_a_switch_or_clear_asks_for_a_tick);
    RUN_TEST(test_not_idle_until_high_swr_is_over);
    RUN_TEST(test_peak_waits_when_a_steady_signal_drops);
    RUN_TEST(test_switching_peak_hold_off_removes_the_mark);
    return UNITY_END();
}

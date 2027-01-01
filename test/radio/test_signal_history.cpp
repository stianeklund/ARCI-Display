#include <cstdint>
#include <initializer_list>

#include "signal_history.h"
#include "unity.h"

namespace {

using radio::SignalHistory;

constexpr int kEmpty = SignalHistory::kEmpty;

// The history with a clock that ticks as the timer of the model does
struct Rig {
    SignalHistory history;
    uint32_t now = 5000;
    int changes = 0;

    void run_ms(uint32_t ms) {
        for (uint32_t done = 0; done < ms; done += 40) {
            now += 40;
            changes += history.tick(now);
        }
    }
    void sample(int dots) { changes += history.sample(dots, now); }
    void transmit(bool on) { changes += history.set_transmit(on, now); }
    int back(int from_end = 0) const { return history.columns()[SignalHistory::kColumns - 1 - from_end]; }
    // The newest columns, the oldest first. All before them must be empty
    void shows(std::initializer_list<int> newest) const {
        const int first = SignalHistory::kColumns - static_cast<int>(newest.size());
        for (int i = 0; i < first; i++) TEST_ASSERT_EQUAL_INT(kEmpty, history.columns()[i]);
        int at = first;
        for (const int expected : newest) TEST_ASSERT_EQUAL_INT(expected, history.columns()[at++]);
    }
};

void test_nothing_before_the_first_sample() {
    Rig rig;
    rig.run_ms(5000);
    rig.shows({});
    TEST_ASSERT_EQUAL_INT(0, rig.changes);
}

void test_a_column_each_second_with_the_highest_sample() {
    Rig rig;
    rig.sample(4);
    rig.run_ms(200);
    rig.sample(20);
    rig.run_ms(200);
    rig.sample(7);
    rig.run_ms(560);
    rig.shows({});  // The second is not over
    rig.run_ms(40);
    rig.shows({20});
    TEST_ASSERT_EQUAL_INT(1, rig.changes);
}

void test_a_second_without_samples_repeats_the_value() {
    Rig rig;
    rig.sample(20);
    rig.sample(9);
    rig.run_ms(3000);
    rig.shows({20, 9, 9});
}

void test_the_oldest_column_goes() {
    Rig rig;
    rig.sample(30);
    rig.run_ms(520);
    rig.sample(3);
    rig.run_ms(59480);
    TEST_ASSERT_EQUAL_INT(30, rig.history.columns()[0]);
    rig.run_ms(1000);
    TEST_ASSERT_EQUAL_INT(3, rig.history.columns()[0]);
}

void test_a_steady_signal_in_a_full_history_changes_nothing() {
    Rig rig;
    rig.sample(12);
    rig.run_ms(61000);
    rig.changes = 0;
    rig.run_ms(5000);
    TEST_ASSERT_EQUAL_INT(0, rig.changes);
}

void test_time_stops_on_transmit_with_one_empty_column() {
    Rig rig;
    rig.sample(10);
    rig.run_ms(2400);
    rig.transmit(true);
    rig.shows({10, 10, kEmpty});
    rig.run_ms(20000);
    rig.shows({10, 10, kEmpty});
    rig.transmit(false);
    rig.sample(18);
    rig.run_ms(960);
    rig.shows({10, 10, kEmpty});
    rig.run_ms(40);
    rig.shows({10, 10, kEmpty, 18});
}

void test_after_transmit_the_meter_starts_from_zero() {
    Rig rig;
    rig.sample(10);
    rig.run_ms(1000);
    rig.transmit(true);
    rig.transmit(false);
    rig.run_ms(2000);
    rig.shows({10, kEmpty, 0, 0});
}

void test_the_second_that_had_begun_stays_before_the_gap() {
    Rig rig;
    rig.sample(10);
    rig.run_ms(1000);
    rig.sample(25);
    rig.run_ms(200);
    rig.transmit(true);
    rig.shows({25, kEmpty});
    rig.transmit(false);
    rig.run_ms(1000);
    rig.shows({25, kEmpty, 0});
}

// With less than a second of receive between two transmissions, that time adds up
void test_a_short_receive_counts_after_the_gap() {
    Rig rig;
    rig.sample(10);
    rig.run_ms(1000);
    rig.transmit(true);
    rig.transmit(false);
    rig.sample(22);
    rig.run_ms(600);
    rig.transmit(true);
    rig.transmit(false);
    rig.run_ms(400);
    rig.shows({10, kEmpty, 22});
}

void test_short_transmissions_make_one_gap() {
    Rig rig;
    rig.sample(10);
    rig.run_ms(1000);
    for (int i = 0; i < 5; i++) {
        rig.transmit(true);
        rig.run_ms(400);
        rig.transmit(false);
        rig.sample(10);
        rig.run_ms(80);
    }
    rig.shows({10, kEmpty});
}

void test_samples_on_transmit_are_ignored() {
    Rig rig;
    rig.sample(5);
    rig.run_ms(1000);
    rig.transmit(true);
    rig.sample(30);
    rig.transmit(false);
    rig.run_ms(2000);
    rig.shows({5, kEmpty, 0, 0});
}

void test_no_gap_in_an_empty_history() {
    Rig rig;
    rig.transmit(true);
    rig.transmit(false);
    rig.shows({});
    rig.run_ms(3000);
    rig.shows({});  // Still no sample
}

void test_clear_empties_all() {
    Rig rig;
    rig.sample(10);
    rig.run_ms(3000);
    rig.history.clear();
    rig.shows({});
    rig.run_ms(3000);
    rig.shows({});
    rig.sample(6);
    rig.run_ms(1000);
    rig.shows({6});
}

void test_a_late_tick_catches_up() {
    Rig rig;
    rig.sample(10);
    rig.now += 3500;
    rig.sample(2);
    rig.shows({10, 10, 10});
    rig.run_ms(520);
    rig.shows({10, 10, 10, 10});
    rig.run_ms(1000);
    TEST_ASSERT_EQUAL_INT(2, rig.back());
}

void test_the_clock_may_wrap() {
    Rig rig;
    rig.now = UINT32_MAX - 500;
    rig.sample(10);
    rig.run_ms(2000);
    rig.shows({10, 10});
}

void test_samples_are_kept_on_the_scale() {
    Rig rig;
    rig.sample(99);
    rig.run_ms(1000);
    rig.shows({30});
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_before_the_first_sample);
    RUN_TEST(test_a_column_each_second_with_the_highest_sample);
    RUN_TEST(test_a_second_without_samples_repeats_the_value);
    RUN_TEST(test_the_oldest_column_goes);
    RUN_TEST(test_a_steady_signal_in_a_full_history_changes_nothing);
    RUN_TEST(test_time_stops_on_transmit_with_one_empty_column);
    RUN_TEST(test_after_transmit_the_meter_starts_from_zero);
    RUN_TEST(test_the_second_that_had_begun_stays_before_the_gap);
    RUN_TEST(test_a_short_receive_counts_after_the_gap);
    RUN_TEST(test_short_transmissions_make_one_gap);
    RUN_TEST(test_samples_on_transmit_are_ignored);
    RUN_TEST(test_no_gap_in_an_empty_history);
    RUN_TEST(test_clear_empties_all);
    RUN_TEST(test_a_late_tick_catches_up);
    RUN_TEST(test_the_clock_may_wrap);
    RUN_TEST(test_samples_are_kept_on_the_scale);
    return UNITY_END();
}

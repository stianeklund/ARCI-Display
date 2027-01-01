#include <cstdint>

#include "last_transmission.h"
#include "unity.h"

namespace {

using radio::LastTransmission;
using radio::Reading;

constexpr int kNone = LastTransmission::kNone;

// The samples with a clock
struct Rig {
    LastTransmission last;
    uint32_t now = 5000;

    void on() { last.set_transmit(true, now); }
    void off() { last.set_transmit(false, now); }
    void tuning(bool runs) { last.set_tuning(runs, now); }
    void power(int dots) { last.sample(Reading::Power, dots, now); }
    void swr(int dots, uint32_t stands_ms = 0) {
        last.sample(Reading::Swr, dots, now);
        now += stands_ms;
    }
    void shows(int power_dots, int swr_dots) const {
        TEST_ASSERT_TRUE(last.result().has_value());
        TEST_ASSERT_EQUAL_INT(power_dots, last.result()->power);
        TEST_ASSERT_EQUAL_INT(swr_dots, last.result()->swr);
    }
};

void test_nothing_before_the_first_transmission() {
    Rig rig;
    rig.power(20);
    rig.swr(3, 500);
    rig.off();
    TEST_ASSERT_FALSE(rig.last.result().has_value());
}

void test_highest_power_and_highest_steady_swr() {
    Rig rig;
    rig.on();
    rig.power(12);
    rig.power(28);
    rig.power(5);
    rig.swr(4, 300);
    rig.swr(6, 200);
    rig.swr(12, 100);  // Too short
    rig.swr(0, 400);
    TEST_ASSERT_FALSE(rig.last.result().has_value());  // Only at the end
    rig.off();
    rig.shows(28, 6);
}

void test_a_swr_stands_for_150_ms() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(4, 150);
    rig.swr(9, 149);
    rig.swr(2, 20);
    rig.off();
    rig.shows(20, 4);
}

void test_the_same_swr_again_stands_on() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(3, 200);
    rig.swr(8, 100);
    rig.swr(8, 100);
    rig.swr(3, 10);
    rig.off();
    rig.shows(20, 8);
}

void test_the_highest_swr_when_none_stood() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(3, 50);
    rig.swr(7, 50);
    rig.swr(0, 50);
    rig.off();
    rig.shows(20, 7);
}

void test_a_dash_without_any_swr() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.now += 1000;
    rig.off();
    rig.shows(20, kNone);
}

void test_without_power_the_former_one_stays() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(3, 500);
    rig.off();
    rig.on();
    rig.power(0);
    rig.swr(9, 500);
    rig.off();
    rig.shows(20, 3);
}

void test_a_new_transmission_takes_nothing_from_the_former_one() {
    Rig rig;
    rig.on();
    rig.power(29);
    rig.swr(9, 500);
    rig.swr(4, 500);
    rig.off();
    rig.on();
    rig.power(6);
    rig.now += 500;
    rig.off();
    rig.shows(6, 4);  // The SWR sent last, not the highest
}

void test_samples_after_the_end_are_ignored() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(3, 500);
    rig.off();
    rig.power(30);
    rig.swr(12, 500);
    rig.off();
    rig.shows(20, 3);
}

void test_while_tuning_the_latest_steady_swr() {
    Rig rig;
    rig.tuning(true);  // Before the radio says that it transmits
    rig.on();
    rig.power(10);
    rig.swr(20, 500);
    rig.swr(8, 300);
    rig.swr(3, 300);
    rig.swr(0, 300);  // The carrier is gone
    rig.off();
    rig.shows(10, 3);
}

void test_an_unchanged_swr_is_the_one_sent_last() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(4, 300);
    rig.off();
    rig.on();
    rig.power(25);
    rig.off();
    rig.shows(25, 4);

    rig.swr(0);  // On receive
    rig.on();
    rig.power(22);
    rig.off();
    rig.shows(22, kNone);
}

void test_while_tuning_a_dash_when_none_stood() {
    Rig rig;
    rig.tuning(true);
    rig.on();
    rig.power(10);
    rig.swr(20, 50);
    rig.off();
    rig.shows(10, kNone);
}

void test_the_end_of_tuning_starts_over() {
    Rig rig;
    rig.on();
    rig.tuning(true);
    rig.power(28);
    rig.swr(20, 500);
    rig.power(8);
    rig.swr(2, 20);
    rig.tuning(false);
    rig.now += 100;
    rig.swr(4, 300);
    rig.off();
    rig.shows(8, 4);  // Neither the 28 dots nor the SWR of 20
}

// ARCI sends a meter only when it changes: what stands at the end of the tuning is of the transmission too
void test_what_stands_after_tuning_counts() {
    Rig rig;
    rig.on();
    rig.tuning(true);
    rig.power(12);
    rig.swr(20, 500);
    rig.swr(3, 500);
    rig.tuning(false);
    rig.now += 2000;
    rig.off();
    rig.shows(12, 3);
}

void test_tuning_without_transmission_changes_nothing() {
    Rig rig;
    rig.on();
    rig.power(20);
    rig.swr(3, 500);
    rig.off();
    rig.tuning(true);
    rig.tuning(false);
    rig.shows(20, 3);
    rig.on();
    rig.power(15);
    rig.swr(12, 500);
    rig.swr(5, 500);
    rig.off();
    rig.shows(15, 12);  // The highest again
}

void test_the_clock_may_wrap() {
    Rig rig;
    rig.now = UINT32_MAX - 100;
    rig.on();
    rig.power(20);
    rig.swr(3, 200);
    rig.swr(9, 100);
    rig.off();
    rig.shows(20, 3);
}

void words(const char *expected, const radio::MeterWords &got) { TEST_ASSERT_EQUAL_STRING(expected, got.data()); }

void test_power_in_words() {
    words("0 W", radio::power_words(0));
    words("2 W", radio::power_words(1));
    words("8 W", radio::power_words(5));
    words("10 W", radio::power_words(6));
    words("25 W", radio::power_words(12));
    words("50 W", radio::power_words(18));
    words("60 W", radio::power_words(20));  // 58.3
    words("95 W", radio::power_words(29));
    words("100 W", radio::power_words(30));
}

void test_swr_in_words() {
    words("1.0", radio::swr_words(0));
    words("1.0", radio::swr_words(1));
    words("1.2", radio::swr_words(3));
    words("1.5", radio::swr_words(6));
    words("2.0", radio::swr_words(12));
    words("3.0", radio::swr_words(15));
    words(">3", radio::swr_words(16));
    words(">3", radio::swr_words(30));
    words("\xE2\x80\x93", radio::swr_words(kNone));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_before_the_first_transmission);
    RUN_TEST(test_highest_power_and_highest_steady_swr);
    RUN_TEST(test_a_swr_stands_for_150_ms);
    RUN_TEST(test_the_same_swr_again_stands_on);
    RUN_TEST(test_the_highest_swr_when_none_stood);
    RUN_TEST(test_a_dash_without_any_swr);
    RUN_TEST(test_without_power_the_former_one_stays);
    RUN_TEST(test_a_new_transmission_takes_nothing_from_the_former_one);
    RUN_TEST(test_samples_after_the_end_are_ignored);
    RUN_TEST(test_while_tuning_the_latest_steady_swr);
    RUN_TEST(test_an_unchanged_swr_is_the_one_sent_last);
    RUN_TEST(test_while_tuning_a_dash_when_none_stood);
    RUN_TEST(test_the_end_of_tuning_starts_over);
    RUN_TEST(test_what_stands_after_tuning_counts);
    RUN_TEST(test_tuning_without_transmission_changes_nothing);
    RUN_TEST(test_the_clock_may_wrap);
    RUN_TEST(test_power_in_words);
    RUN_TEST(test_swr_in_words);
    return UNITY_END();
}

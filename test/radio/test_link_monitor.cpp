#include "link_monitor.h"
#include "unity.h"

namespace {

using radio::LinkMonitor;
using State = radio::LinkMonitor::State;

constexpr uint32_t kLimit = 190000;

void expect(State expected, const LinkMonitor &link) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(link.state()));
}

void test_unknown_until_the_first_message() {
    LinkMonitor link(kLimit, 0);
    expect(State::Unknown, link);
    link.tick(5000);
    expect(State::Unknown, link);
    link.message(5001);
    expect(State::Connected, link);
}

void test_lost_when_nothing_ever_arrives() {
    LinkMonitor link(kLimit, 1000);
    link.tick(1000 + kLimit);
    expect(State::Unknown, link);
    link.tick(1001 + kLimit);
    expect(State::Lost, link);
}

void test_lost_after_the_time_limit_since_the_last_message() {
    LinkMonitor link(kLimit, 0);
    link.message(100);
    link.message(50000);
    link.tick(50000 + kLimit);
    expect(State::Connected, link);
    link.tick(50001 + kLimit);
    expect(State::Lost, link);
}

void test_any_message_ends_lost() {
    LinkMonitor link(kLimit, 0);
    link.tick(kLimit + 1);
    link.message(kLimit + 500);
    expect(State::Connected, link);
    link.tick(kLimit + 1000);
    expect(State::Connected, link);
}

void test_radio_off_and_on_again() {
    LinkMonitor link(kLimit, 0);
    link.power(false, 10);
    expect(State::RadioOff, link);
    link.message(20);  // As UIPS from the console: it says nothing about the radio
    expect(State::RadioOff, link);
    link.power(true, 5000);
    expect(State::Connected, link);
}

void test_lost_wins_over_radio_off() {
    LinkMonitor link(kLimit, 0);
    link.power(false, 0);
    link.tick(kLimit + 1);
    expect(State::Lost, link);
}

void test_radio_is_still_off_when_the_link_returns() {
    LinkMonitor link(kLimit, 0);
    link.power(false, 0);
    link.tick(kLimit + 1);
    link.message(kLimit + 2);
    expect(State::RadioOff, link);
}

void test_power_message_ends_lost() {
    LinkMonitor link(kLimit, 0);
    link.tick(kLimit + 1);
    link.power(true, kLimit + 2);
    expect(State::Connected, link);
}

void test_clock_wrap() {
    constexpr uint32_t kStart = UINT32_MAX - 1000;
    LinkMonitor link(kLimit, kStart);
    link.message(kStart);
    link.tick(kStart + 500);
    expect(State::Connected, link);
    link.tick(5000);
    expect(State::Connected, link);
    link.tick(kStart + kLimit + 1);
    expect(State::Lost, link);
}

void test_stays_lost_for_a_whole_turn_of_the_clock() {
    LinkMonitor link(kLimit, 0);
    link.message(100);
    link.tick(101 + kLimit);
    link.tick(100);
    expect(State::Lost, link);
}

// The radio can still say that it is on just after it was switched off
void test_late_power_on_does_not_hide_that_the_radio_is_off() {
    LinkMonitor link(kLimit, 0);
    link.power(false, 5000);
    link.power(true, 6999);
    expect(State::RadioOff, link);
    link.power(true, 7000);
    expect(State::Connected, link);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_unknown_until_the_first_message);
    RUN_TEST(test_lost_when_nothing_ever_arrives);
    RUN_TEST(test_lost_after_the_time_limit_since_the_last_message);
    RUN_TEST(test_any_message_ends_lost);
    RUN_TEST(test_radio_off_and_on_again);
    RUN_TEST(test_lost_wins_over_radio_off);
    RUN_TEST(test_radio_is_still_off_when_the_link_returns);
    RUN_TEST(test_power_message_ends_lost);
    RUN_TEST(test_clock_wrap);
    RUN_TEST(test_stays_lost_for_a_whole_turn_of_the_clock);
    RUN_TEST(test_late_power_on_does_not_hide_that_the_radio_is_off);
    return UNITY_END();
}

#include "link_monitor.h"
#include "unity.h"

namespace {

using radio::LinkMonitor;
using State = radio::LinkMonitor::State;

constexpr uint32_t kLimit = LinkMonitor::kLostAfterMs;

void expect(State expected, const LinkMonitor &link) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(link.state()));
}

void test_unknown_until_the_first_message() {
    LinkMonitor link(0);
    expect(State::Unknown, link);
    link.tick(5000);
    expect(State::Unknown, link);
    link.message(5001);
    expect(State::Connected, link);
}

void test_lost_when_nothing_ever_arrives() {
    LinkMonitor link(1000);
    link.tick(1000 + kLimit);
    expect(State::Unknown, link);
    link.tick(1001 + kLimit);
    expect(State::Lost, link);
}

void test_lost_after_the_time_limit_since_the_last_message() {
    LinkMonitor link(0);
    link.message(100);
    link.message(50000);
    link.tick(50000 + kLimit);
    expect(State::Connected, link);
    link.tick(50001 + kLimit);
    expect(State::Lost, link);
}

void test_any_message_ends_lost() {
    LinkMonitor link(0);
    link.tick(kLimit + 1);
    link.message(kLimit + 500);
    expect(State::Connected, link);
    link.tick(kLimit + 1000);
    expect(State::Connected, link);
}

void test_radio_off_and_on_again() {
    LinkMonitor link(0);
    link.power(false, 10);
    expect(State::RadioOff, link);
    link.message(20);  // As UIPS from the console: it says nothing about the radio
    expect(State::RadioOff, link);
    link.power(true, 5000);
    expect(State::Connected, link);
}

void test_lost_wins_over_radio_off() {
    LinkMonitor link(0);
    link.power(false, 0);
    link.tick(kLimit + 1);
    expect(State::Lost, link);
}

void test_radio_is_still_off_when_the_link_returns() {
    LinkMonitor link(0);
    link.power(false, 0);
    link.tick(kLimit + 1);
    link.message(kLimit + 2);
    expect(State::RadioOff, link);
}

void test_power_message_ends_lost() {
    LinkMonitor link(0);
    link.tick(kLimit + 1);
    link.power(true, kLimit + 2);
    expect(State::Connected, link);
}

void test_clock_wrap() {
    constexpr uint32_t kStart = UINT32_MAX - 1000;
    LinkMonitor link(kStart);
    link.message(kStart);
    link.tick(kStart + 500);
    expect(State::Connected, link);
    link.tick(5000);
    expect(State::Connected, link);
    link.tick(kStart + kLimit + 1);
    expect(State::Lost, link);
}

void test_stays_lost_for_a_whole_turn_of_the_clock() {
    LinkMonitor link(0);
    link.message(100);
    link.tick(101 + kLimit);
    link.tick(100);
    expect(State::Lost, link);
}

// The radio can still say that it is on just after it was switched off
void test_late_power_on_does_not_hide_that_the_radio_is_off() {
    LinkMonitor link(0);
    link.power(false, 5000);
    link.power(true, 6999);
    expect(State::RadioOff, link);
    link.power(true, 7000);
    expect(State::Connected, link);
}

// Seconds from the start to end, with an answer to each question when answers is true. Returns the questions
int run_seconds(LinkMonitor &link, uint32_t start, int seconds, bool answers) {
    int questions = 0;
    for (int second = 1; second <= seconds; ++second) {
        const uint32_t now = start + second * 1000;
        link.tick(now);
        if (!link.take_question(now)) continue;
        ++questions;
        if (answers) link.message(now + 50);
    }
    return questions;
}

void test_quiet_radio_stays_connected_while_arci_answers() {
    LinkMonitor link(0);
    link.message(0);
    const int questions = run_seconds(link, 0, 600, true);
    expect(State::Connected, link);
    TEST_ASSERT_INT_WITHIN(5, 55, questions);
}

void test_radio_that_is_off_is_not_lost_while_arci_answers() {
    LinkMonitor link(0);
    link.power(false, 0);
    run_seconds(link, 0, 600, true);
    expect(State::RadioOff, link);
}

void test_no_question_while_messages_come() {
    LinkMonitor link(0);
    for (uint32_t now = 0; now < 600000; now += 1000) {
        if (now % 9000 == 0) link.message(now);
        TEST_ASSERT_FALSE(link.take_question(now));
    }
}

// ARCI starts again with its updates on, and does not say so
void test_question_while_messages_come_with_the_updates_off() {
    LinkMonitor link(0);
    int questions = 0;
    for (uint32_t now = 0; now < 600000; now += 1000) {
        link.message(now);
        questions += link.take_question(now, true);
    }
    TEST_ASSERT_EQUAL_INT(59, questions);
}

void test_two_questions_before_the_link_is_lost() {
    LinkMonitor link(0);
    link.message(0);
    TEST_ASSERT_FALSE(link.take_question(9999));
    TEST_ASSERT_TRUE(link.take_question(10000));
    TEST_ASSERT_FALSE(link.take_question(10001));  // Not again before the answer had time
    TEST_ASSERT_FALSE(link.take_question(19999));
    TEST_ASSERT_TRUE(link.take_question(20000));
    link.tick(kLimit);
    expect(State::Connected, link);
    link.tick(kLimit + 1);
    expect(State::Lost, link);
}

void test_keeps_asking_while_lost_but_not_faster() {
    LinkMonitor link(0);
    TEST_ASSERT_EQUAL_INT(60, run_seconds(link, 0, 600, false));
    expect(State::Lost, link);
    link.message(600500);
    expect(State::Connected, link);
}

void test_questions_go_on_when_the_clock_wraps() {
    constexpr uint32_t kStart = UINT32_MAX - 5000;
    LinkMonitor link(kStart);
    link.message(kStart);
    TEST_ASSERT_FALSE(link.take_question(kStart + 9999));
    TEST_ASSERT_TRUE(link.take_question(kStart + 10000));
    TEST_ASSERT_FALSE(link.take_question(kStart + 11000));
    TEST_ASSERT_TRUE(link.take_question(kStart + 20000));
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
    RUN_TEST(test_quiet_radio_stays_connected_while_arci_answers);
    RUN_TEST(test_radio_that_is_off_is_not_lost_while_arci_answers);
    RUN_TEST(test_no_question_while_messages_come);
    RUN_TEST(test_question_while_messages_come_with_the_updates_off);
    RUN_TEST(test_two_questions_before_the_link_is_lost);
    RUN_TEST(test_keeps_asking_while_lost_but_not_faster);
    RUN_TEST(test_questions_go_on_when_the_clock_wraps);
    return UNITY_END();
}

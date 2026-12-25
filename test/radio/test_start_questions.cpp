#include "start_questions.h"
#include "unity.h"

namespace {

using radio::LinkMonitor;
using radio::StartQuestions;
using Ask = StartQuestions::Ask;
using State = LinkMonitor::State;

void expect(Ask expected, Ask ask) { TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(ask)); }

// One call each second with nothing new from the radio
void expect_nothing(StartQuestions &questions, State link, uint32_t from_ms, uint32_t to_ms) {
    for (uint32_t now = from_ms; now <= to_ms; now += 1000) expect(Ask::Nothing, questions.next(link, false, now));
}

void test_the_power_is_asked_until_there_is_an_answer() {
    StartQuestions questions;
    expect(Ask::Power, questions.next(State::Unknown, false, 1000));
    expect_nothing(questions, State::Unknown, 2000, 3000);
    expect(Ask::Power, questions.next(State::Connected, false, 4000));
    expect_nothing(questions, State::Connected, 5000, 6000);
    expect(Ask::Power, questions.next(State::Connected, false, 7000));
    expect(Ask::All, questions.next(State::Connected, true, 8000));
}

void test_everything_is_asked_two_times() {
    StartQuestions questions;
    questions.next(State::Unknown, false, 1000);
    expect(Ask::All, questions.next(State::Connected, true, 2000));
    expect(Ask::Nothing, questions.next(State::Connected, true, 3000));
    expect_nothing(questions, State::Connected, 4000, 11'000);
    expect(Ask::All, questions.next(State::Connected, false, 12'000));
    for (uint32_t now = 13'000; now < 200'000; now += 1000) {
        expect(Ask::Nothing, questions.next(State::Connected, true, now));
    }
}

void test_again_when_the_radio_is_switched_on() {
    StartQuestions questions;
    questions.next(State::Connected, true, 1000);
    expect_nothing(questions, State::RadioOff, 2000, 60'000);
    expect(Ask::All, questions.next(State::Connected, true, 61'000));
    expect_nothing(questions, State::Connected, 62'000, 70'000);
    expect(Ask::All, questions.next(State::Connected, false, 71'000));
}

// The radio can still send "on" just after it was switched off: the link stays RadioOff
void test_a_late_on_does_not_use_up_the_questions() {
    StartQuestions questions;
    questions.next(State::Connected, true, 1000);
    questions.next(State::RadioOff, false, 2000);
    expect(Ask::Nothing, questions.next(State::RadioOff, true, 3000));
    expect_nothing(questions, State::RadioOff, 4000, 30'000);
    expect(Ask::All, questions.next(State::Connected, true, 31'000));
}

void test_again_when_the_link_is_back() {
    StartQuestions questions;
    questions.next(State::Connected, true, 1000);
    questions.next(State::Connected, false, 11'000);
    expect_nothing(questions, State::Lost, 40'000, 60'000);
    expect(Ask::Power, questions.next(State::Connected, false, 61'000));
    expect(Ask::All, questions.next(State::Connected, true, 62'000));
}

void test_the_radio_was_off_when_the_link_was_lost() {
    StartQuestions questions;
    questions.next(State::RadioOff, false, 1000);
    questions.next(State::Lost, false, 30'000);
    expect(Ask::Power, questions.next(State::RadioOff, false, 60'000));
    expect_nothing(questions, State::RadioOff, 61'000, 90'000);
    expect(Ask::All, questions.next(State::Connected, true, 91'000));
}

void test_again_when_the_updates_are_back() {
    StartQuestions questions;
    TEST_ASSERT_TRUE(questions.waits_for_power());
    questions.next(State::Connected, true, 1000);
    TEST_ASSERT_FALSE(questions.waits_for_power());
    questions.next(State::Connected, false, 11'000);
    questions.missed();
    TEST_ASSERT_TRUE(questions.waits_for_power());
    expect(Ask::Power, questions.next(State::Connected, false, 61'000));
    expect(Ask::All, questions.next(State::Connected, true, 62'000));

    questions.next(State::RadioOff, false, 63'000);
    questions.missed();
    expect(Ask::Power, questions.next(State::RadioOff, false, 90'000));
    expect_nothing(questions, State::RadioOff, 91'000, 99'000);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_power_is_asked_until_there_is_an_answer);
    RUN_TEST(test_everything_is_asked_two_times);
    RUN_TEST(test_again_when_the_radio_is_switched_on);
    RUN_TEST(test_a_late_on_does_not_use_up_the_questions);
    RUN_TEST(test_again_when_the_link_is_back);
    RUN_TEST(test_the_radio_was_off_when_the_link_was_lost);
    RUN_TEST(test_again_when_the_updates_are_back);
    return UNITY_END();
}

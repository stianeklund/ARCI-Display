#include "f_key_check.h"

#include <cstring>

#include "unity.h"

using namespace radio;
using Answers = FKeyCheck::Answers;

namespace {

constexpr uint32_t kStart = UINT32_MAX - 300;  // The clock goes round
// F1 to F6 have five macros, one of them twice. The last six places are F1 to F6 held
constexpr KeyPlaces kPlaces = {7, 3, 0, 50, 3, 12, 20, 21, 22, 23, 24, 25};

FKeyCheck started(uint32_t now = kStart) {
    FKeyCheck check;
    check.start(now);
    return check;
}
void answer_all(FKeyCheck &check, uint32_t now) {
    check.places(kPlaces, now);
    for (const uint8_t id : {3, 7, 12, 50}) check.macro(id);
}

void test_asks_nothing_by_itself() {
    FKeyCheck check;
    TEST_ASSERT_EQUAL_STRING("", check.next(kStart).text);
    answer_all(check, kStart);
    TEST_ASSERT_TRUE(check.answers(kStart) == Answers::Waiting);
}

void test_asks_the_places_and_then_only_their_macros() {
    FKeyCheck check = started();
    TEST_ASSERT_EQUAL_STRING("MXA;", check.next(kStart).text);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", check.next(kStart + 10).text, "It waits for the answer");
    check.places(kPlaces, kStart + 10);
    TEST_ASSERT_EQUAL_STRING("MXR03;MXR07;MXR12;MXR50;", check.next(kStart + 10).text);
    for (const uint8_t id : {3, 7, 12}) check.macro(id);
    TEST_ASSERT_TRUE(check.answers(kStart + 20) == Answers::Waiting);
    check.macro(50);
    TEST_ASSERT_TRUE(check.answers(kStart + 20) == Answers::All);
    TEST_ASSERT_EQUAL_STRING("", check.next(kStart + 5000).text);
    TEST_ASSERT_TRUE(check.answers(kStart + 5000) == Answers::All);
}

void test_keys_without_macros_need_no_more() {
    FKeyCheck check = started();
    check.next(kStart);
    check.places({}, kStart);
    TEST_ASSERT_EQUAL_STRING("", check.next(kStart).text);
    TEST_ASSERT_TRUE(check.answers(kStart) == Answers::All);
}

void test_asks_again_for_what_is_missing() {
    FKeyCheck check = started();
    check.next(kStart);
    TEST_ASSERT_EQUAL_STRING("", check.next(kStart + FKeyCheck::kAskAgainMs - 1).text);
    TEST_ASSERT_EQUAL_STRING("MXA;", check.next(kStart + FKeyCheck::kAskAgainMs).text);
    check.places(kPlaces, kStart + 510);
    check.next(kStart + 510);
    check.macro(3);
    check.macro(12);
    TEST_ASSERT_EQUAL_STRING("MXR07;MXR50;", check.next(kStart + 510 + FKeyCheck::kAskAgainMs).text);
}

void test_says_when_no_answer_comes() {
    FKeyCheck check = started();
    check.next(kStart);
    TEST_ASSERT_TRUE(check.answers(kStart + FKeyCheck::kNoAnswerMs - 1) == Answers::Waiting);
    TEST_ASSERT_TRUE(check.answers(kStart + FKeyCheck::kNoAnswerMs) == Answers::Missing);
    answer_all(check, kStart + 3000);
    TEST_ASSERT_TRUE_MESSAGE(check.answers(kStart + 3000) == Answers::All, "A late answer counts too");
}

void test_an_answer_of_before_does_not_count() {
    FKeyCheck check = started();
    answer_all(check, kStart);
    check.stop();
    TEST_ASSERT_TRUE(check.answers(kStart) == Answers::Waiting);
    TEST_ASSERT_EQUAL_STRING("", check.next(kStart + 5000).text);
    check.start(kStart + 5000);
    TEST_ASSERT_TRUE(check.answers(kStart + 5000) == Answers::Waiting);
    TEST_ASSERT_EQUAL_STRING("MXA;", check.next(kStart + 5000).text);
    check.places(kPlaces, kStart + 5000);
    TEST_ASSERT_EQUAL_STRING("MXR03;MXR07;MXR12;MXR50;", check.next(kStart + 5000).text);
}

void test_a_key_that_gets_another_macro_must_be_asked() {
    FKeyCheck check = started();
    answer_all(check, kStart);
    KeyPlaces changed = kPlaces;
    changed[2] = 9;
    check.places(changed, kStart + 5000);
    TEST_ASSERT_TRUE(check.answers(kStart + 5000) == Answers::Waiting);
    TEST_ASSERT_EQUAL_STRING("MXR09;", check.next(kStart + 5000).text);
    check.places(changed, kStart + 5010);
    TEST_ASSERT_EQUAL_STRING_MESSAGE("", check.next(kStart + 5010).text, "The same places again ask nothing twice");
    check.macro(9);
    TEST_ASSERT_TRUE(check.answers(kStart + 5010) == Answers::All);
}

void test_all_questions_fit_in_one_message() {
    FKeyCheck check = started();
    check.places({1, 2, 3, 4, 5, 6}, kStart);
    TEST_ASSERT_EQUAL_STRING("MXR01;MXR02;MXR03;MXR04;MXR05;MXR06;", check.next(kStart).text);
}

void test_numbers_that_do_not_exist() {
    FKeyCheck check = started();
    check.places({51, 255, 1}, kStart);
    check.macro(0);
    check.macro(51);
    TEST_ASSERT_EQUAL_STRING("MXR01;", check.next(kStart).text);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_asks_nothing_by_itself);
    RUN_TEST(test_asks_the_places_and_then_only_their_macros);
    RUN_TEST(test_keys_without_macros_need_no_more);
    RUN_TEST(test_asks_again_for_what_is_missing);
    RUN_TEST(test_says_when_no_answer_comes);
    RUN_TEST(test_an_answer_of_before_does_not_count);
    RUN_TEST(test_a_key_that_gets_another_macro_must_be_asked);
    RUN_TEST(test_all_questions_fit_in_one_message);
    RUN_TEST(test_numbers_that_do_not_exist);
    return UNITY_END();
}

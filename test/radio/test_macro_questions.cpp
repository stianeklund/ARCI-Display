#include "macro_questions.h"

#include <cstdlib>
#include <cstring>

#include "unity.h"

using namespace radio;

namespace {

constexpr int kMessagesForAll = 5;

// ARCI answers each number in the message, except one
void answer(MacroQuestions &questions, const MacroFrame &message, int lost = 0) {
    for (const char *at = message.text; *at != '\0'; at += strlen("MXR01;")) {
        const int id = atoi(at + strlen("MXR"));
        if (id != lost) questions.answered(static_cast<uint8_t>(id));
    }
}

void test_asks_nothing_by_itself() {
    MacroQuestions questions;
    TEST_ASSERT_EQUAL_STRING("", questions.next().text);
}

void test_asks_all_numbers_ten_in_a_message() {
    MacroQuestions questions;
    questions.ask_all();
    const MacroFrame first = questions.next();
    TEST_ASSERT_EQUAL_STRING("MXR01;MXR02;MXR03;MXR04;MXR05;MXR06;MXR07;MXR08;MXR09;MXR10;", first.text);
    answer(questions, first);
    for (int i = 2; i < kMessagesForAll; ++i) answer(questions, questions.next());
    const MacroFrame last = questions.next();
    TEST_ASSERT_EQUAL_STRING("MXR41;MXR42;MXR43;MXR44;MXR45;MXR46;MXR47;MXR48;MXR49;MXR50;", last.text);
    TEST_ASSERT_FALSE(questions.complete());
    answer(questions, last);
    TEST_ASSERT_TRUE(questions.complete());
    TEST_ASSERT_EQUAL_STRING("", questions.next().text);
}

// Fault: the macro stayed away until the next refresh
void test_a_lost_answer_is_asked_again() {
    MacroQuestions questions;
    questions.ask_all();
    for (int i = 0; i < kMessagesForAll; ++i) answer(questions, questions.next(), 17);
    const MacroFrame again = questions.next();
    TEST_ASSERT_EQUAL_STRING("MXR17;", again.text);
    answer(questions, again);
    TEST_ASSERT_EQUAL_STRING("", questions.next().text);
}

void test_stops_when_arci_does_not_answer() {
    MacroQuestions questions;
    questions.ask_all();
    int messages = 0;
    while (questions.next().text[0] != '\0' && messages < 100) ++messages;
    TEST_ASSERT_EQUAL_INT(3 * kMessagesForAll, messages);
    TEST_ASSERT_FALSE(questions.complete());
    TEST_ASSERT_EQUAL_STRING("", questions.next().text);

    questions.ask_all();
    TEST_ASSERT_EQUAL_INT(0, strncmp("MXR01;", questions.next().text, 6));
}

void test_ignores_numbers_that_do_not_exist() {
    MacroQuestions questions;
    questions.ask_all();
    questions.answered(0);
    questions.answered(51);
    for (int i = 0; i < kMessagesForAll; ++i) answer(questions, questions.next());
    TEST_ASSERT_EQUAL_STRING("", questions.next().text);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_asks_nothing_by_itself);
    RUN_TEST(test_asks_all_numbers_ten_in_a_message);
    RUN_TEST(test_a_lost_answer_is_asked_again);
    RUN_TEST(test_stops_when_arci_does_not_answer);
    RUN_TEST(test_ignores_numbers_that_do_not_exist);
    return UNITY_END();
}

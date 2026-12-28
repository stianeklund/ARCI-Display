#include "arci_tx_limit.h"

#include <string>

#include "unity.h"

using radio::ArciTxLimit;

namespace {

std::string s_sent;
bool s_queue_full = false;

bool send(const char *message) {
    if (s_queue_full) return false;
    s_sent += message;
    return true;
}

void expect_sent(const char *messages) {
    TEST_ASSERT_EQUAL_STRING(messages, s_sent.c_str());
    s_sent.clear();
}

void test_the_message_has_three_digits() {
    TEST_ASSERT_EQUAL_STRING("UITL030;", radio::tx_limit_message(30)->data());
    TEST_ASSERT_EQUAL_STRING("UITL090;", radio::tx_limit_message(90)->data());
    TEST_ASSERT_EQUAL_STRING("UITL300;", radio::tx_limit_message(300)->data());
    TEST_ASSERT_EQUAL_STRING("UITL600;", radio::tx_limit_message(600)->data());
}

void test_no_message_for_what_arci_does_not_take() {
    constexpr int kValues[] = {-30, 0, 29, 601, 1000};
    for (const int value : kValues) TEST_ASSERT_FALSE(radio::tx_limit_message(value).has_value());

    ArciTxLimit limit;
    limit.link(true);
    limit.tell(0, send);
    expect_sent("");
}

void test_nothing_before_arci_is_heard() {
    ArciTxLimit limit;
    TEST_ASSERT_FALSE(limit.due());
    limit.tell(300, send);
    limit.forgotten();
    limit.tell(300, send);
    expect_sent("");
}

void test_told_once_when_arci_is_heard() {
    ArciTxLimit limit;
    for (int second = 0; second < 3; second++) {
        limit.link(true);
        limit.tell(300, send);
    }
    TEST_ASSERT_FALSE(limit.due());
    expect_sent("UITL300;");
}

// The client can read its settings only after it has started
void test_stays_due_until_the_value_can_be_read() {
    ArciTxLimit limit;
    limit.link(true);
    TEST_ASSERT_TRUE(limit.due());
    limit.link(true);
    TEST_ASSERT_TRUE(limit.due());
    limit.tell(120, send);
    expect_sent("UITL120;");
}

void test_told_again_after_the_link_was_lost() {
    ArciTxLimit limit;
    limit.link(true);
    limit.tell(300, send);
    limit.link(false);
    limit.tell(300, send);
    expect_sent("UITL300;");
    limit.link(true);
    limit.tell(300, send);
    expect_sent("UITL300;");
}

void test_told_again_when_arci_has_forgotten() {
    ArciTxLimit limit;
    limit.link(true);
    limit.tell(300, send);
    limit.forgotten();
    limit.tell(60, send);
    expect_sent("UITL300;UITL060;");
}

void test_offered_again_when_the_queue_is_full() {
    ArciTxLimit limit;
    limit.link(true);
    s_queue_full = true;
    limit.tell(30, send);
    TEST_ASSERT_TRUE(limit.due());
    expect_sent("");
    s_queue_full = false;
    limit.tell(30, send);
    expect_sent("UITL030;");
    TEST_ASSERT_FALSE(limit.due());
}

}  // namespace

void setUp() {
    s_sent.clear();
    s_queue_full = false;
}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_message_has_three_digits);
    RUN_TEST(test_no_message_for_what_arci_does_not_take);
    RUN_TEST(test_nothing_before_arci_is_heard);
    RUN_TEST(test_told_once_when_arci_is_heard);
    RUN_TEST(test_stays_due_until_the_value_can_be_read);
    RUN_TEST(test_told_again_after_the_link_was_lost);
    RUN_TEST(test_told_again_when_arci_has_forgotten);
    RUN_TEST(test_offered_again_when_the_queue_is_full);
    return UNITY_END();
}

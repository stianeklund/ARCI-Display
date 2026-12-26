#include <cstdint>

#include "transmit_watch.h"
#include "unity.h"

namespace {

using radio::TransmitWatch;

void test_not_known_before_the_first_answer() {
    TransmitWatch watch;
    watch.tick(0, true);
    TEST_ASSERT_FALSE(watch.known());
    TEST_ASSERT_TRUE(watch.must_ask(0, true));
    watch.heard(100);
    TEST_ASSERT_TRUE(watch.known());
    TEST_ASSERT_FALSE(watch.must_ask(100, true));
}

void test_a_quiet_radio_stays_known_with_automatic_updates() {
    TransmitWatch watch;
    watch.heard(0);
    watch.tick(3'600'000, true);
    TEST_ASSERT_TRUE(watch.known());
    TEST_ASSERT_FALSE(watch.must_ask(3'600'000, true));
}

void test_without_automatic_updates_the_answer_gets_old() {
    TransmitWatch watch;
    const uint32_t start = UINT32_MAX - 1000;  // The clock wraps
    watch.heard(start);
    TEST_ASSERT_FALSE(watch.must_ask(start + TransmitWatch::kAskAgainMs - 1, false));
    TEST_ASSERT_TRUE(watch.must_ask(start + TransmitWatch::kAskAgainMs, false));
    watch.tick(start + TransmitWatch::kForgetMs, false);
    TEST_ASSERT_TRUE(watch.known());
    watch.tick(start + TransmitWatch::kForgetMs + 1, false);
    TEST_ASSERT_FALSE(watch.known());
}

void test_forgets() {
    TransmitWatch watch;
    watch.heard(0);
    watch.forget();
    TEST_ASSERT_FALSE(watch.known());
    TEST_ASSERT_TRUE(watch.must_ask(1, true));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_not_known_before_the_first_answer);
    RUN_TEST(test_a_quiet_radio_stays_known_with_automatic_updates);
    RUN_TEST(test_without_automatic_updates_the_answer_gets_old);
    RUN_TEST(test_forgets);
    return UNITY_END();
}

#include "priming.h"
#include "unity.h"

using usb_audio::Priming;

void setUp() {}
void tearDown() {}

static void test_silence_until_the_target_is_reached() {
    Priming priming(576);
    TEST_ASSERT_FALSE(priming.take(0, 192));
    TEST_ASSERT_FALSE(priming.take(574, 192));
    TEST_ASSERT_TRUE(priming.take(576, 192));
    TEST_ASSERT_EQUAL_UINT32(0, priming.missed());
}

static void test_plays_below_the_target_once_started() {
    Priming priming(576);
    TEST_ASSERT_TRUE(priming.take(576, 192));
    TEST_ASSERT_TRUE(priming.take(384, 192));
    TEST_ASSERT_TRUE(priming.take(192, 192));
}

static void test_primes_again_after_running_empty_and_counts_the_silence() {
    Priming priming(576);
    TEST_ASSERT_TRUE(priming.take(576, 192));
    TEST_ASSERT_FALSE(priming.take(190, 192));
    TEST_ASSERT_FALSE(priming.take(384, 192));
    TEST_ASSERT_TRUE(priming.take(576, 192));
    TEST_ASSERT_EQUAL_UINT32(2, priming.missed());
}

static void test_reset_starts_over() {
    Priming priming(576);
    priming.take(576, 192);
    priming.take(0, 192);
    priming.reset();
    TEST_ASSERT_EQUAL_UINT32(0, priming.missed());
    TEST_ASSERT_FALSE(priming.take(384, 192));
    TEST_ASSERT_EQUAL_UINT32(0, priming.missed());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_silence_until_the_target_is_reached);
    RUN_TEST(test_plays_below_the_target_once_started);
    RUN_TEST(test_primes_again_after_running_empty_and_counts_the_silence);
    RUN_TEST(test_reset_starts_over);
    return UNITY_END();
}

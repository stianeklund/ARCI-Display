// When changed settings are written
#include "unity.h"
#include "write_delay.h"

using rrc::WriteDelay;

void setUp() {}
void tearDown() {}

static void nothing_to_write_sleeps_for_good() {
    WriteDelay delay;
    TEST_ASSERT_FALSE(delay.wait_ms(0).has_value());
    delay.activity(true, 10);
    delay.activity(false, 20);
    TEST_ASSERT_FALSE(delay.wait_ms(30).has_value());
}

static void a_second_after_the_latest_change() {
    WriteDelay delay;
    delay.changed(1000);
    TEST_ASSERT_EQUAL_UINT32(1000, *delay.wait_ms(1000));
    delay.changed(1600);
    TEST_ASSERT_EQUAL_UINT32(900, *delay.wait_ms(1700));
    TEST_ASSERT_EQUAL_UINT32(0, *delay.wait_ms(2600));
    delay.writing();
    TEST_ASSERT_FALSE(delay.wait_ms(2600).has_value());
}

static void not_while_keying_and_two_seconds_after() {
    WriteDelay delay;
    delay.activity(true, 500);
    delay.changed(1000);
    TEST_ASSERT_FALSE(delay.wait_ms(1000).has_value());  // The end of the keying wakes the task
    TEST_ASSERT_FALSE(delay.wait_ms(60000).has_value());
    delay.activity(false, 61000);
    TEST_ASSERT_EQUAL_UINT32(2000, *delay.wait_ms(61000));
    TEST_ASSERT_EQUAL_UINT32(0, *delay.wait_ms(63000));
}

static void keying_that_came_and_went_counts_too() {
    WriteDelay delay;
    delay.changed(1000);
    delay.activity(false, 1900);  // Both ends seen at once
    TEST_ASSERT_EQUAL_UINT32(1900, *delay.wait_ms(2000));
    delay.changed(3800);  // A change just before the end of the quiet time: a second from here
    TEST_ASSERT_EQUAL_UINT32(1000, *delay.wait_ms(3800));
}

static void the_clock_may_wrap() {
    WriteDelay delay;
    delay.activity(true, UINT32_MAX - 3000);
    delay.activity(false, UINT32_MAX - 500);
    delay.changed(UINT32_MAX - 100);
    TEST_ASSERT_EQUAL_UINT32(1500, *delay.wait_ms(UINT32_MAX));
    TEST_ASSERT_EQUAL_UINT32(0, *delay.wait_ms(1500));
    delay.writing();
    delay.changed(400);  // Long after, with the keying forgotten
    TEST_ASSERT_EQUAL_UINT32(1000, *delay.wait_ms(400));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(nothing_to_write_sleeps_for_good);
    RUN_TEST(a_second_after_the_latest_change);
    RUN_TEST(not_while_keying_and_two_seconds_after);
    RUN_TEST(keying_that_came_and_went_counts_too);
    RUN_TEST(the_clock_may_wrap);
    return UNITY_END();
}

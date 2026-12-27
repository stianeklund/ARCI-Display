#include "element_clock.h"
#include "spread.h"
#include "unity.h"

using rrc::ElementClock;
using rrc::Spread;

void setUp() {}
void tearDown() {}

static void min_mean_and_max() {
    Spread spread;
    TEST_ASSERT_EQUAL_INT32(0, spread.avg());
    spread.add(-30);
    spread.add(60);
    spread.add(30);
    TEST_ASSERT_EQUAL_UINT32(3, spread.count);
    TEST_ASSERT_EQUAL_INT32(-30, spread.min);
    TEST_ASSERT_EQUAL_INT32(60, spread.max);
    TEST_ASSERT_EQUAL_INT32(20, spread.avg());
}

static void totals_take_intervals_also_empty_ones() {
    Spread total;
    Spread interval;
    total.merge(interval);
    interval.add(100);
    total.merge(interval);
    total.merge(Spread{});
    interval = {};
    interval.add(50);
    total.merge(interval);
    TEST_ASSERT_EQUAL_UINT32(2, total.count);
    TEST_ASSERT_EQUAL_INT32(50, total.min);
    TEST_ASSERT_EQUAL_INT32(100, total.max);
}

static void element_starts_are_compared_with_the_tick_count() {
    ElementClock clock;
    TEST_ASSERT_FALSE(clock.start(100, 5'000'000).has_value());
    TEST_ASSERT_EQUAL_INT32(0, *clock.start(220, 5'120'000));
    TEST_ASSERT_EQUAL_INT32(250, *clock.start(340, 5'240'250));
    TEST_ASSERT_EQUAL_INT32(-250, *clock.start(460, 5'360'000));
    // A new sequence after a pause
    TEST_ASSERT_FALSE(clock.start(461 + ElementClock::kMaxGapTicks, 9'000'000).has_value());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(min_mean_and_max);
    RUN_TEST(totals_take_intervals_also_empty_ones);
    RUN_TEST(element_starts_are_compared_with_the_tick_count);
    return UNITY_END();
}

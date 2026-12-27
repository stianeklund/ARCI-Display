#include "tick_schedule.h"
#include "unity.h"

using rrc::TickSchedule;

void setUp() {}
void tearDown() {}

static void one_tick_for_each_millisecond() {
    TickSchedule schedule;
    schedule.start(500);
    TEST_ASSERT_EQUAL_UINT32(0, schedule.take(1499).run);
    TEST_ASSERT_EQUAL_UINT32(1, schedule.take(1500).run);
    TEST_ASSERT_EQUAL_UINT32(0, schedule.take(2000).run);
    const auto due = schedule.take(2530);
    TEST_ASSERT_EQUAL_UINT32(1, due.run);
    TEST_ASSERT_EQUAL_UINT32(30, due.late_us);
}

static void a_delay_is_caught_up() {
    TickSchedule schedule;
    schedule.start(0);
    const auto due = schedule.take(7'400);  // Ticks of 1 to 7 ms
    TEST_ASSERT_EQUAL_UINT32(7, due.run);
    TEST_ASSERT_EQUAL_UINT32(0, due.dropped);
    TEST_ASSERT_EQUAL_UINT32(6'400, due.late_us);
    TEST_ASSERT_EQUAL_UINT32(0, schedule.take(7'999).run);
    TEST_ASSERT_EQUAL_UINT32(1, schedule.take(8'000).run);
}

static void a_long_stall_is_limited_and_counted() {
    TickSchedule schedule;
    schedule.start(0);
    const auto due = schedule.take(250'000);
    TEST_ASSERT_EQUAL_UINT32(TickSchedule::kMaxCatchUp, due.run);
    TEST_ASSERT_EQUAL_UINT32(250 - TickSchedule::kMaxCatchUp, due.dropped);
    // The dropped ticks are gone for good
    TEST_ASSERT_EQUAL_UINT32(1, schedule.take(251'000).run);
}

static void no_drift_over_many_late_wakes() {
    TickSchedule schedule;
    schedule.start(0);
    uint32_t ticks = 0;
    for (int64_t now = 1'300; now <= 1'000'300; now += 1'000) {
        ticks += schedule.take(now).run;
    }
    TEST_ASSERT_EQUAL_UINT32(1000, ticks);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(one_tick_for_each_millisecond);
    RUN_TEST(a_delay_is_caught_up);
    RUN_TEST(a_long_stall_is_limited_and_counted);
    RUN_TEST(no_drift_over_many_late_wakes);
    return UNITY_END();
}

#include "protocol_clock.h"
#include "unity.h"

void setUp() {}
void tearDown() {}

using rrc::ProtocolClock;

static void every_millisecond_is_one_tick() {
    ProtocolClock clock;
    TEST_ASSERT_EQUAL_UINT32(0, clock.advance(1000).ticks);
    TEST_ASSERT_EQUAL_UINT32(100, clock.advance(1100).ticks);
    TEST_ASSERT_EQUAL_UINT32(3, clock.advance(1103).ticks);
    TEST_ASSERT_EQUAL_UINT32(0, clock.advance(1103).ticks);
}

static void older_time_and_wrap() {
    ProtocolClock clock;
    clock.advance(0xfffffff0u);
    TEST_ASSERT_EQUAL_UINT32(0, clock.advance(0xffffffe0u).ticks);
    TEST_ASSERT_FALSE(clock.stalled_at(0xffffffe0u));
    TEST_ASSERT_EQUAL_UINT32(0x20, clock.advance(0x10u).ticks);
}

static void a_long_gap_is_a_stall_and_the_ticks_are_capped() {
    ProtocolClock clock;
    clock.advance(0);
    TEST_ASSERT_FALSE(clock.advance(499).stalled);
    TEST_ASSERT_FALSE(clock.stalled_at(998));
    TEST_ASSERT_TRUE(clock.stalled_at(999));
    const auto due = clock.advance(10'000);
    TEST_ASSERT_TRUE(due.stalled);
    TEST_ASSERT_EQUAL_UINT32(ProtocolClock::kMaxTicks, due.ticks);
    TEST_ASSERT_EQUAL_UINT32(100, clock.advance(10'100).ticks);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(every_millisecond_is_one_tick);
    RUN_TEST(older_time_and_wrap);
    RUN_TEST(a_long_gap_is_a_stall_and_the_ticks_are_capped);
    return UNITY_END();
}

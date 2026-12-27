#include "key_latch.h"
#include "unity.h"

using rrc::KeyLatch;
using rrc::KeyLine;
using rrc::line_bit;

void setUp() {}
void tearDown() {}

static void take_gives_each_edge_once() {
    KeyLatch latch;
    latch.record(KeyLine::kDash, 100, true);
    latch.record(KeyLine::kStraight, 200, true);
    const KeyLatch::Edges edges = latch.take();
    TEST_ASSERT_EQUAL_UINT8(line_bit(KeyLine::kDash) | line_bit(KeyLine::kStraight), edges.lines);
    TEST_ASSERT_EQUAL_UINT32(100, edges.us[1]);
    TEST_ASSERT_EQUAL_UINT32(200, edges.us[2]);
    TEST_ASSERT_EQUAL_UINT8(edges.lines, edges.closed);
    TEST_ASSERT_EQUAL_UINT8(0, latch.take().lines);
}

static void the_first_edge_keeps_its_time() {
    KeyLatch latch;
    latch.record(KeyLine::kDot, 100, true);
    latch.record(KeyLine::kDot, 130, true);
    TEST_ASSERT_EQUAL_UINT32(100, latch.take().us[0]);
    latch.record(KeyLine::kDot, 500, true);
    TEST_ASSERT_EQUAL_UINT32(500, latch.take().us[0]);
}

static void an_edge_that_read_open_is_no_closure() {
    KeyLatch latch;
    latch.record(KeyLine::kDot, 100, false);
    KeyLatch::Edges edges = latch.take();
    TEST_ASSERT_EQUAL_UINT8(line_bit(KeyLine::kDot), edges.lines);
    TEST_ASSERT_EQUAL_UINT8(0, edges.closed);
    // The time is that of the edge that read closed
    latch.record(KeyLine::kDot, 200, false);
    latch.record(KeyLine::kDot, 210, true);
    edges = latch.take();
    TEST_ASSERT_EQUAL_UINT8(line_bit(KeyLine::kDot), edges.closed);
    TEST_ASSERT_EQUAL_UINT32(210, edges.us[0]);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(take_gives_each_edge_once);
    RUN_TEST(the_first_edge_keeps_its_time);
    RUN_TEST(an_edge_that_read_open_is_no_closure);
    return UNITY_END();
}

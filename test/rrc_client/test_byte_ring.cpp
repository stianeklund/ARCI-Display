#include <array>

#include "byte_ring.h"
#include "unity.h"

void setUp() {}
void tearDown() {}

static void keeps_order_over_the_wrap_and_reports_what_fits() {
    rrc::ByteRing<4> ring;
    const std::array<uint8_t, 6> data = {1, 2, 3, 4, 5, 6};
    TEST_ASSERT_EQUAL(3, ring.push(std::span(data).first(3)));
    TEST_ASSERT_EQUAL(1, ring.pop());
    TEST_ASSERT_EQUAL(2, ring.push(std::span(data).subspan(3)));
    TEST_ASSERT_EQUAL(0, ring.free());
    for (int expected = 2; expected <= 5; ++expected) {
        TEST_ASSERT_EQUAL(expected, ring.pop());
    }
    TEST_ASSERT_EQUAL(-1, ring.pop());
    TEST_ASSERT_TRUE(ring.empty());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(keeps_order_over_the_wrap_and_reports_what_fits);
    return UNITY_END();
}

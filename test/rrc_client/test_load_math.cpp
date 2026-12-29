// The arithmetic of the load meter
#include "load_math.h"
#include "unity.h"

using namespace rrc;

void setUp() {}
void tearDown() {}

namespace {

void the_loop_is_sized_from_the_calibration() {
    // 30000 iterations in 36000 cycles at 360 MHz are 100 us, so 20 ms take 6 000 000
    TEST_ASSERT_EQUAL_UINT32(6'000'000, loop_iterations(30'000, 36'000, 360, 20'000));
    TEST_ASSERT_EQUAL_UINT32(0, loop_iterations(30'000, 0, 360, 20'000));
}

void load_is_the_share_of_the_time_taken_away() {
    TEST_ASSERT_EQUAL_UINT32(0, load_per_mille(20'000, 20'000));
    TEST_ASSERT_EQUAL_UINT32(0, load_per_mille(20'000, 19'990));  // Faster than the calibration
    TEST_ASSERT_EQUAL_UINT32(500, load_per_mille(20'000, 40'000));
    TEST_ASSERT_EQUAL_UINT32(48, load_per_mille(20'000, 21'000));  // 47.6 rounded
    TEST_ASSERT_EQUAL_UINT32(0, load_per_mille(20'000, 0));
}

void mean_and_maximum_are_of_the_samples_since_the_last_take() {
    LoadSummary summary;
    summary.add(10);
    summary.add(30);
    summary.add(23);
    const LoadSummary::Result first = summary.take();
    TEST_ASSERT_EQUAL_UINT32(21, first.mean);
    TEST_ASSERT_EQUAL_UINT32(30, first.max);
    const LoadSummary::Result empty = summary.take();
    TEST_ASSERT_EQUAL_UINT32(0, empty.mean);
    TEST_ASSERT_EQUAL_UINT32(0, empty.max);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_loop_is_sized_from_the_calibration);
    RUN_TEST(load_is_the_share_of_the_time_taken_away);
    RUN_TEST(mean_and_maximum_are_of_the_samples_since_the_last_take);
    return UNITY_END();
}

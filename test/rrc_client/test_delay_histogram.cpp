#include "delay_histogram.h"
#include "unity.h"

using rrc::DelayHistogram;

void setUp() {}
void tearDown() {}

static void nothing_has_no_median() {
    TEST_ASSERT_FALSE(DelayHistogram{}.median_ms().has_value());
}

static void a_few_wrong_values_do_not_move_it() {
    DelayHistogram histogram;
    for (const int32_t us : {12'100, 12'900, 13'500, 41'000, 42'000}) {
        histogram.add(us);
    }
    TEST_ASSERT_EQUAL_UINT32(13, *histogram.median_ms());
}

static void merged_and_out_of_range() {
    DelayHistogram a;
    DelayHistogram b;
    a.add(-500);
    b.add(900'000);
    b.add(900'000);
    a.merge(b);
    TEST_ASSERT_EQUAL_UINT32(DelayHistogram::kBins - 1, *a.median_ms());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(nothing_has_no_median);
    RUN_TEST(a_few_wrong_values_do_not_move_it);
    RUN_TEST(merged_and_out_of_range);
    return UNITY_END();
}

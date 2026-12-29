#include <cmath>
#include <algorithm>
#include <cstdlib>

#include "tone_source.h"
#include "unity.h"

void setUp() {}
void tearDown() {}

static void test_frequency_and_amplitude() {
    ToneSource source(1234);
    int rising = 0;
    int peak = 0;
    int last = source.next();
    for (int i = 1; i < 48000 * 10; ++i) {
        const int sample = source.next();
        rising += last < 0 && sample >= 0;
        peak = std::max(peak, std::abs(sample));
        last = sample;
    }
    TEST_ASSERT_INT_WITHIN(1, 12340, rising);
    TEST_ASSERT_INT_WITHIN(1, 8000, peak);
}

// No step between blocks
static void test_phase_is_continuous() {
    ToneSource source(1234);
    const double k = 2 * std::cos(2 * 3.14159265358979323846 * 1234 / 48000);
    double before = source.next();
    double last = source.next();
    for (int i = 0; i < 48000; ++i) {
        const double sample = source.next();
        TEST_ASSERT_TRUE(std::abs(sample - k * last + before) < 3);
        before = last;
        last = sample;
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_frequency_and_amplitude);
    RUN_TEST(test_phase_is_continuous);
    return UNITY_END();
}

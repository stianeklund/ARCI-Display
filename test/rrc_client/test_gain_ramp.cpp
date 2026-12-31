// The volume steps and their ramp
#include <cmath>

#include "gain_ramp.h"
#include "tone_outputs.h"
#include "unity.h"

void setUp() {}
void tearDown() {}

static void steps_of_2_5_db_from_off_to_unity() {
    TEST_ASSERT_EQUAL_INT32(0, rrc::volume_gain(0));
    TEST_ASSERT_EQUAL_INT32(rrc::kUnityGain, rrc::volume_gain(rrc::kVolumeSteps));
    TEST_ASSERT_EQUAL_INT32(rrc::kUnityGain, rrc::volume_gain(200));
    for (uint8_t step = 1; step < rrc::kVolumeSteps; ++step) {
        const double db = 20 * std::log10(static_cast<double>(rrc::volume_gain(step)) / rrc::kUnityGain);
        TEST_ASSERT_DOUBLE_WITHIN(0.1, -2.5 * (rrc::kVolumeSteps - step), db);
    }
}

static void a_change_goes_sample_by_sample() {
    rrc::GainRamp ramp;
    ramp.aim(0);
    int samples = 0;
    int32_t before = rrc::kUnityGain;
    while (!ramp.silent()) {
        const int32_t gain = ramp.next();
        TEST_ASSERT_LESS_OR_EQUAL_INT32(rrc::GainRamp::kStep, before - gain);
        before = gain;
        ++samples;
    }
    TEST_ASSERT_EQUAL_INT(1024, samples);
    TEST_ASSERT_TRUE(ramp.settled());
    ramp.aim(100);
    TEST_ASSERT_FALSE(ramp.settled());
    TEST_ASSERT_FALSE(ramp.silent());
    TEST_ASSERT_EQUAL_INT32(32, ramp.next());
    for (int i = 0; i < 10; ++i) {
        ramp.next();
    }
    TEST_ASSERT_EQUAL_INT32(100, ramp.next());
    ramp.set(7);
    TEST_ASSERT_EQUAL_INT32(7, ramp.next());
}

static void skipping_is_as_taking_the_gains_one_by_one() {
    for (const int32_t target : {0, 100, 12345, static_cast<int>(rrc::kUnityGain)}) {
        rrc::GainRamp skipped, taken;
        skipped.aim(target);
        taken.aim(target);
        for (int block = 0; block < 20; ++block) {
            skipped.skip(96);
            for (int i = 0; i < 96; ++i) {
                taken.next();
            }
            rrc::GainRamp a = skipped, b = taken;
            TEST_ASSERT_EQUAL_INT32(b.next(), a.next());
        }
    }
}

// The sample that ends a ramp down to 0 has no level left: it does not replace the sound, though there is a tone
static void the_last_sample_of_a_ramp_down_leaves_the_sound() {
    rrc::ToneOutputs outputs;
    outputs.set_speaker(0);
    for (int i = 1; i < rrc::kUnityGain / rrc::GainRamp::kStep; ++i) {
        TEST_ASSERT_TRUE(outputs.next(true, INT32_MAX).speaker.active);
    }
    const rrc::ToneSample last = outputs.next(true, INT32_MAX);
    TEST_ASSERT_FALSE(last.speaker.active);
    TEST_ASSERT_EQUAL_INT16(0, last.speaker.level);
    TEST_ASSERT_TRUE(outputs.settled());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(skipping_is_as_taking_the_gains_one_by_one);
    RUN_TEST(steps_of_2_5_db_from_off_to_unity);
    RUN_TEST(a_change_goes_sample_by_sample);
    RUN_TEST(the_last_sample_of_a_ramp_down_leaves_the_sound);
    return UNITY_END();
}

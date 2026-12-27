#include <cmath>
#include <vector>

#include "level_meter.h"
#include "unity.h"

using rrc::LevelMeter;

void setUp() {}
void tearDown() {}

namespace {

std::vector<int16_t> second_of_sine(double amplitude) {
    std::vector<int16_t> sound(LevelMeter::kWindowSamples);
    for (size_t i = 0; i < sound.size(); ++i) {
        sound[i] = static_cast<int16_t>(std::lround(amplitude * std::sin(2 * 3.14159265358979 * 1000 * i / 48000.0)));
    }
    return sound;
}

void silence_until_a_window_is_whole() {
    LevelMeter meter;
    const std::vector<int16_t> loud(LevelMeter::kWindowSamples - 1, 20000);
    meter.add(loud);
    TEST_ASSERT_EQUAL_FLOAT(LevelMeter::kFloorDb, meter.read().peak_dbfs);
    TEST_ASSERT_EQUAL_FLOAT(LevelMeter::kFloorDb, meter.read().rms_dbfs);
}

void a_full_scale_sine() {
    LevelMeter meter;
    meter.add(second_of_sine(32767));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, meter.read().peak_dbfs);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -3.01f, meter.read().rms_dbfs);
}

void a_tenth_of_full_scale_in_blocks() {
    LevelMeter meter;
    const std::vector<int16_t> sound = second_of_sine(3277);
    for (size_t at = 0; at < sound.size(); at += board_audio::kBlockSamples) {
        meter.add({sound.data() + at, board_audio::kBlockSamples});
    }
    TEST_ASSERT_FLOAT_WITHIN(0.05f, -20.0f, meter.read().peak_dbfs);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, -23.01f, meter.read().rms_dbfs);
}

// The most negative sample has no positive twin, and a window starts from nothing
void full_scale_and_then_silence() {
    LevelMeter meter;
    meter.add(std::vector<int16_t>(LevelMeter::kWindowSamples, -32768));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, meter.read().peak_dbfs);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, meter.read().rms_dbfs);
    meter.add(std::vector<int16_t>(LevelMeter::kWindowSamples, 0));
    TEST_ASSERT_EQUAL_FLOAT(LevelMeter::kFloorDb, meter.read().peak_dbfs);
    TEST_ASSERT_EQUAL_FLOAT(LevelMeter::kFloorDb, meter.read().rms_dbfs);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(silence_until_a_window_is_whole);
    RUN_TEST(a_full_scale_sine);
    RUN_TEST(a_tenth_of_full_scale_in_blocks);
    RUN_TEST(full_scale_and_then_silence);
    return UNITY_END();
}

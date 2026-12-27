#include "delay_meter.h"
#include "unity.h"

using board_audio::Block;
using board_audio::kBlockUs;
using board_audio::samples_us;
using rrc::DelayMeter;

void setUp() {}
void tearDown() {}

namespace {

constexpr Block kSilence{};

uint32_t total(const DelayMeter::Rejected &rejected) {
    return rejected.too_early + rejected.too_late + rejected.not_heard;
}

Block with_sound_from(size_t first, int16_t level) {
    Block block{};
    for (size_t i = first; i < block.size(); ++i) {
        block[i] = level;
    }
    return block;
}

// Silent speaker and microphone noise until a closing edge may be measured. Returns the time then
uint32_t become_quiet(DelayMeter &meter, uint32_t now, int16_t noise = 20) {
    for (uint32_t i = 0; i < DelayMeter::kQuietBlocks + 100; ++i) {
        now += kBlockUs;
        meter.speaker(now, true);
        meter.microphone(now, with_sound_from(0, noise));
    }
    return now;
}

}  // namespace

static void quiet_needs_300_ms_of_silence() {
    DelayMeter meter;
    for (uint32_t i = 0; i < DelayMeter::kQuietBlocks - 1; ++i) {
        meter.speaker(i * kBlockUs, true);
        TEST_ASSERT_FALSE(meter.quiet());
    }
    meter.speaker(1'000'000, true);
    TEST_ASSERT_TRUE(meter.quiet());
    meter.speaker(1'002'000, false);
    TEST_ASSERT_FALSE(meter.quiet());
}

static void delay_to_the_block_and_to_the_sound() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    meter.edge(edge);
    TEST_ASSERT_FALSE(meter.speaker(edge + 700, true).has_value());
    TEST_ASSERT_EQUAL_UINT32(1'500, *meter.speaker(edge + 1'500, false));
    TEST_ASSERT_FALSE(meter.speaker(edge + 3'500, false).has_value());  // Only the first block
    TEST_ASSERT_FALSE(meter.microphone(edge + 4'000, kSilence).has_value());
    // The block ends 8 ms after the edge and the sound starts in its middle
    constexpr size_t kHalf = board_audio::kBlockSamples / 2;
    const auto delay = meter.microphone(edge + 8'000, with_sound_from(kHalf, 2000));
    TEST_ASSERT_EQUAL_UINT32(8'000 - samples_us(kHalf - 1), *delay);
    TEST_ASSERT_FALSE(meter.microphone(edge + 10'000, with_sound_from(0, 2000)).has_value());
    TEST_ASSERT_EQUAL_UINT32(0, total(meter.rejected()));
}

static void a_weak_tone_is_heard_in_a_quiet_room() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0, 40);
    TEST_ASSERT_INT32_WITHIN(60, 130, meter.threshold());
    meter.edge(edge);
    meter.speaker(edge + 1'000, false);
    TEST_ASSERT_TRUE(meter.microphone(edge + 8'000, with_sound_from(0, 200)).has_value());
}

static void noise_raises_the_threshold() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0, 500);
    TEST_ASSERT_INT32_WITHIN(20, 500, meter.noise_floor());
    meter.edge(edge);
    meter.speaker(edge + 1'000, false);
    TEST_ASSERT_FALSE(meter.microphone(edge + 6'000, with_sound_from(0, 1500)).has_value());
    TEST_ASSERT_TRUE(meter.microphone(edge + 8'000, with_sound_from(0, 2500)).has_value());
}

static void a_contact_without_a_tone_is_forgotten() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    meter.edge(edge);
    meter.speaker(edge + DelayMeter::kToneStartLimitUs + 1, true);
    TEST_ASSERT_TRUE(meter.quiet());
    TEST_ASSERT_EQUAL_UINT32(0, total(meter.rejected()));
}

static void an_edge_after_the_block_was_taken_is_kept() {
    DelayMeter meter;
    const uint32_t now = become_quiet(meter, 0);
    meter.edge(now + 100);  // The interrupt came between the write and this call
    meter.speaker(now, true);
    TEST_ASSERT_TRUE(meter.speaker(now + 2'000, false).has_value());
}

static void a_sound_too_early_to_be_the_tone_is_rejected() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    meter.edge(edge);
    meter.speaker(edge + 1'000, false);
    TEST_ASSERT_FALSE(meter.microphone(edge + 3'000, with_sound_from(1, 3000)).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, meter.rejected().too_early);
    TEST_ASSERT_EQUAL_UINT32(1, total(meter.rejected()));
}

static void sound_before_the_block_is_not_looked_at() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    meter.edge(edge);
    meter.speaker(edge + 4'000, false);
    // A click of the paddle, captured before the tone was handed over
    TEST_ASSERT_FALSE(meter.microphone(edge + 3'000, with_sound_from(0, 3000)).has_value());
    TEST_ASSERT_TRUE(meter.microphone(edge + 10'000, with_sound_from(0, 3000)).has_value());
    TEST_ASSERT_EQUAL_UINT32(0, total(meter.rejected()));
}

static void a_tone_that_is_not_heard_is_rejected() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    meter.edge(edge);
    meter.speaker(edge + 1'000, false);
    meter.microphone(edge + DelayMeter::kMaxDelayUs + 1, kSilence);
    TEST_ASSERT_EQUAL_UINT32(0, total(meter.rejected()));  // Still listening, to tell late from never
    meter.microphone(edge + DelayMeter::kGiveUpUs + 1, kSilence);
    TEST_ASSERT_EQUAL_UINT32(1, meter.rejected().not_heard);
    TEST_ASSERT_FALSE(meter.microphone(edge + 110'000, with_sound_from(0, 3000)).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, total(meter.rejected()));
}

static void a_late_sound_is_told_from_no_sound() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    meter.edge(edge);
    meter.speaker(edge + 1'000, false);
    TEST_ASSERT_FALSE(meter.microphone(edge + DelayMeter::kMaxDelayUs + 4'000, with_sound_from(0, 3000)).has_value());
    TEST_ASSERT_EQUAL_UINT32(1, meter.rejected().too_late);
    TEST_ASSERT_EQUAL_UINT32(1, total(meter.rejected()));
}

static void the_peak_while_the_tone_sounds_is_kept() {
    DelayMeter meter;
    const uint32_t edge = become_quiet(meter, 0);
    TEST_ASSERT_EQUAL_INT32(0, meter.take_tone_peak());  // Noise while the speaker is silent does not count
    meter.edge(edge);
    meter.speaker(edge + 1'000, false);
    meter.microphone(edge + 6'000, with_sound_from(0, 120));
    meter.microphone(edge + 8'000, with_sound_from(0, 90));
    TEST_ASSERT_EQUAL_INT32(120, meter.take_tone_peak());
    TEST_ASSERT_EQUAL_INT32(0, meter.take_tone_peak());
}

static void the_clock_may_wrap() {
    DelayMeter meter;
    become_quiet(meter, 0);
    const uint32_t edge = UINT32_MAX - 1'000;
    meter.edge(edge);
    TEST_ASSERT_EQUAL_UINT32(2'000, *meter.speaker(edge + 2'000, false));
    TEST_ASSERT_TRUE(meter.microphone(edge + 8'000, with_sound_from(0, 3000)).has_value());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(quiet_needs_300_ms_of_silence);
    RUN_TEST(delay_to_the_block_and_to_the_sound);
    RUN_TEST(a_weak_tone_is_heard_in_a_quiet_room);
    RUN_TEST(noise_raises_the_threshold);
    RUN_TEST(a_contact_without_a_tone_is_forgotten);
    RUN_TEST(an_edge_after_the_block_was_taken_is_kept);
    RUN_TEST(a_sound_too_early_to_be_the_tone_is_rejected);
    RUN_TEST(sound_before_the_block_is_not_looked_at);
    RUN_TEST(a_tone_that_is_not_heard_is_rejected);
    RUN_TEST(a_late_sound_is_told_from_no_sound);
    RUN_TEST(the_peak_while_the_tone_sounds_is_kept);
    RUN_TEST(the_clock_may_wrap);
    return UNITY_END();
}

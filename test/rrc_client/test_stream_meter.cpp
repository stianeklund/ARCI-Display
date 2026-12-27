#include "stream_meter.h"
#include "unity.h"

using rrc::StreamMeter;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint16_t kSamples = 160;

void a_steady_stream_has_its_packet_time_as_gap() {
    StreamMeter meter;
    for (uint16_t i = 0; i < 100; ++i) {
        meter.frame(i, i * kSamples, kSamples, 1000 + i * 20u);
    }
    TEST_ASSERT_EQUAL(20, meter.take_longest_gap_ms());
    TEST_ASSERT_FALSE(meter.keep_alive_only());
    TEST_ASSERT_EQUAL(0, meter.take_longest_gap_ms());
}

// Sequence and timestamp both went on: frames were on the way and did not arrive
void a_hole_in_the_stream_is_a_gap() {
    StreamMeter meter;
    meter.frame(65530, 0, kSamples, 1000);
    meter.frame(14, 20 * kSamples, kSamples, 1400);  // Over the wrap of the sequence number
    TEST_ASSERT_EQUAL(400, meter.take_longest_gap_ms());
    TEST_ASSERT_FALSE(meter.keep_alive_only());
}

// The sender numbers the frames it does not send, the timestamp only counts those it sends
void throttled_frames_are_no_gap() {
    StreamMeter meter;
    meter.frame(1, kSamples, kSamples, 1000);
    meter.frame(51, 2 * kSamples, kSamples, 2000);
    meter.frame(101, 3 * kSamples, kSamples, 3000);
    TEST_ASSERT_EQUAL(0, meter.take_longest_gap_ms());
    TEST_ASSERT_TRUE(meter.keep_alive_only());
    meter.frame(102, 4 * kSamples, kSamples, 3020);
    TEST_ASSERT_FALSE(meter.keep_alive_only());
    TEST_ASSERT_EQUAL(20, meter.take_longest_gap_ms());
}

void duplicates_and_late_frames_change_nothing() {
    StreamMeter meter;
    meter.frame(10, 10 * kSamples, kSamples, 1000);
    meter.frame(11, 11 * kSamples, kSamples, 1020);
    meter.frame(11, 11 * kSamples, kSamples, 1900);
    meter.frame(9, 9 * kSamples, kSamples, 1900);
    meter.frame(12, 12 * kSamples, kSamples, 1040);
    TEST_ASSERT_EQUAL(20, meter.take_longest_gap_ms());
    TEST_ASSERT_FALSE(meter.keep_alive_only());
}

void the_first_frame_of_a_call_follows_nothing() {
    StreamMeter meter;
    meter.frame(10, 10 * kSamples, kSamples, 1000);
    meter.restart();
    meter.frame(11, 11 * kSamples, kSamples, 90000);
    TEST_ASSERT_EQUAL(0, meter.take_longest_gap_ms());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(a_steady_stream_has_its_packet_time_as_gap);
    RUN_TEST(a_hole_in_the_stream_is_a_gap);
    RUN_TEST(throttled_frames_are_no_gap);
    RUN_TEST(duplicates_and_late_frames_change_nothing);
    RUN_TEST(the_first_frame_of_a_call_follows_nothing);
    return UNITY_END();
}

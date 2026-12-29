#include <cstdint>
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "tone_check.h"
#include "tone_source.h"
#include "unity.h"

namespace {

constexpr int kRate = 48000;
constexpr int kHertz = 1367;

std::vector<int16_t> tone(int samples) {
    ToneSource source(kHertz);
    std::vector<int16_t> sound(samples);
    for (int16_t &sample : sound) {
        sample = static_cast<int16_t>(source.next() + std::rand() % 3 - 1);  // +-1 LSB of noise
    }
    return sound;
}

ToneCheck run(const std::vector<int16_t> &sound) {
    ToneCheck check(kHertz);
    for (const int16_t sample : sound) {
        check.add(sample);
    }
    return check;
}

enum class Fault { kDropSample, kRepeatSample, kDropPacket, kRepeatBlock, kSilence };

// At many places, because how much a fault shows depends on the phase it hits
void expect_one_glitch(Fault fault) {
    const std::vector<int16_t> clean = tone(kRate / 2);
    for (int at = kRate / 4; at < kRate / 4 + 72; ++at) {
        std::vector<int16_t> sound = clean;
        const auto place = sound.begin() + at;
        switch (fault) {
            case Fault::kDropSample:
                sound.erase(place);
                break;
            case Fault::kRepeatSample:
                sound.insert(place, clean[at]);
                break;
            case Fault::kDropPacket:
                sound.erase(place, place + 48);
                break;
            case Fault::kRepeatBlock:
                sound.insert(place, clean.begin() + at - 96, clean.begin() + at);
                break;
            case Fault::kSilence:
                std::fill(place, place + 96, 0);
                break;
        }
        const ToneCheck check = run(sound);
        TEST_ASSERT_EQUAL_UINT32(1, check.glitches());
        TEST_ASSERT_EQUAL_UINT32(0, check.dropouts());
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

static void test_one_sample_dropped() { expect_one_glitch(Fault::kDropSample); }
static void test_one_sample_repeated() { expect_one_glitch(Fault::kRepeatSample); }
static void test_a_packet_dropped() { expect_one_glitch(Fault::kDropPacket); }
static void test_a_block_repeated() { expect_one_glitch(Fault::kRepeatBlock); }
static void test_2_ms_of_silence() { expect_one_glitch(Fault::kSilence); }

static void test_a_minute_of_clean_tone() {
    const ToneCheck check = run(tone(60 * kRate));
    TEST_ASSERT_EQUAL_UINT32(0, check.glitches());
    TEST_ASSERT_EQUAL_UINT32(0, check.dropouts());
}

static void test_start_and_stop_are_dropouts_at_most() {
    for (int length = kRate / 2; length < kRate / 2 + 72; ++length) {
        std::vector<int16_t> sound(kRate / 10, 0);
        const std::vector<int16_t> on = tone(length);
        sound.insert(sound.end(), on.begin(), on.end());
        sound.insert(sound.end(), kRate / 10, 0);
        sound.insert(sound.end(), on.begin(), on.end());
        const ToneCheck check = run(sound);
        TEST_ASSERT_EQUAL_UINT32(0, check.glitches());
        TEST_ASSERT_EQUAL_UINT32(1, check.dropouts());
    }
}

static void test_not_armed_before_100_ms_of_tone() {
    std::vector<int16_t> sound = tone(kRate / 20);
    sound.erase(sound.begin() + 1000);
    sound.insert(sound.end(), kRate / 10, 0);
    const ToneCheck check = run(sound);
    TEST_ASSERT_EQUAL_UINT32(0, check.glitches());
    TEST_ASSERT_EQUAL_UINT32(0, check.dropouts());
}

static void test_reset_clears_the_counts() {
    std::vector<int16_t> sound = tone(kRate / 2);
    sound.erase(sound.begin() + kRate / 4);
    ToneCheck check = run(sound);
    check.reset();
    TEST_ASSERT_EQUAL_UINT32(0, check.glitches());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_one_sample_dropped);
    RUN_TEST(test_one_sample_repeated);
    RUN_TEST(test_a_packet_dropped);
    RUN_TEST(test_a_block_repeated);
    RUN_TEST(test_2_ms_of_silence);
    RUN_TEST(test_a_minute_of_clean_tone);
    RUN_TEST(test_start_and_stop_are_dropouts_at_most);
    RUN_TEST(test_not_armed_before_100_ms_of_tone);
    RUN_TEST(test_reset_clears_the_counts);
    return UNITY_END();
}

#include <array>
#include <vector>

#include "sound_tap.h"
#include "unity.h"

using rrc::SoundSource;
using rrc::SoundTap;

void setUp() {}
void tearDown() {}

namespace {

struct Tap {
    std::array<int16_t, SoundTap::kSamples> storage{};
    SoundTap tap;
    int16_t next = 0;

    Tap() { tap.set_storage(storage.data()); }

    // One block of each source, counting up; the microphone's are negative
    void write(int blocks = 1, bool goes_out = true) {
        for (int i = 0; i < blocks; ++i) {
            board_audio::Block radio, microphone;
            for (size_t k = 0; k < radio.size(); ++k) {
                radio[k] = next;
                microphone[k] = static_cast<int16_t>(-next);
                next = static_cast<int16_t>((next + 1) % 20000);
            }
            tap.write(radio, microphone, goes_out);
        }
    }

    std::vector<int16_t> read(size_t max = SoundTap::kSamples) {
        std::vector<int16_t> samples(max);
        samples.resize(tap.read(samples.data(), max));
        return samples;
    }
};

void nothing_comes_while_it_is_closed() {
    Tap t;
    t.write(3);
    TEST_ASSERT_EQUAL(0, t.read().size());
    t.tap.open(SoundSource::kRadio);
    t.write();
    t.tap.close();
    t.write();
    TEST_ASSERT_EQUAL(96, t.read().size());
    TEST_ASSERT_EQUAL(0, t.tap.dropped());
}

void the_sound_comes_in_order_over_the_end_of_the_ring() {
    Tap t;
    t.tap.open(SoundSource::kRadio);
    int16_t expected = 0;
    for (int round = 0; round < 200; ++round) {
        t.write(3);
        for (const size_t max : {100u, 1000u}) {
            for (const int16_t sample : t.read(max)) {
                TEST_ASSERT_EQUAL(expected, sample);
                expected = static_cast<int16_t>((expected + 1) % 20000);
            }
        }
    }
    TEST_ASSERT_EQUAL(t.next, expected);
}

// Opened anew for the other source: nothing of the first is left
void the_sent_microphone_can_be_chosen() {
    Tap t;
    t.tap.open(SoundSource::kRadio);
    t.write(2);
    t.tap.open(SoundSource::kSent);
    t.write();
    const std::vector<int16_t> sound = t.read();
    TEST_ASSERT_EQUAL(96, sound.size());
    TEST_ASSERT_EQUAL(-192, sound[0]);
}

// Silence in its place while it does not go out; the radio's sound is as it is
void the_microphone_is_silence_while_it_is_not_sent() {
    Tap t;
    t.tap.open(SoundSource::kSent);
    t.write();  // Sound that goes out, then 100 blocks, over the end of the ring, that do not
    t.read();
    for (int i = 0; i < 100; ++i) {
        t.write(1, false);
        const std::vector<int16_t> sound = t.read();
        TEST_ASSERT_EQUAL(96, sound.size());
        for (const int16_t sample : sound) {
            TEST_ASSERT_EQUAL(0, sample);
        }
    }
    t.write();
    TEST_ASSERT_EQUAL(-101 * 96, t.read()[0]);

    t.tap.open(SoundSource::kRadio);
    t.write(1, false);
    TEST_ASSERT_EQUAL(102 * 96, t.read()[0]);
}

void old_sound_is_dropped_after_a_long_pause() {
    Tap t;
    t.tap.open(SoundSource::kRadio);
    t.write(100);  // 42 blocks fit
    TEST_ASSERT_EQUAL(58 * 96, t.tap.dropped());
    TEST_ASSERT_EQUAL(0, t.read().size());
    TEST_ASSERT_EQUAL(100 * 96, t.tap.dropped());
    t.write();
    const std::vector<int16_t> sound = t.read();
    TEST_ASSERT_EQUAL(96, sound.size());
    TEST_ASSERT_EQUAL(100 * 96, sound[0]);
}

void a_rest_drops_old_sound_without_counting_it() {
    Tap t;
    t.tap.open(SoundSource::kRadio);
    t.tap.rest();
    t.write(100);
    TEST_ASSERT_EQUAL(0, t.read().size());
    TEST_ASSERT_EQUAL(0, t.tap.dropped());
    t.write(2);
    TEST_ASSERT_EQUAL(192, t.read().size());
    // Read again: what is lost now counts
    t.write(100);
    TEST_ASSERT_EQUAL(58 * 96, t.tap.dropped());

    // A short rest loses nothing
    t.read();
    t.tap.rest();
    t.write(3);
    TEST_ASSERT_EQUAL(3 * 96, t.read().size());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(nothing_comes_while_it_is_closed);
    RUN_TEST(the_sound_comes_in_order_over_the_end_of_the_ring);
    RUN_TEST(the_sent_microphone_can_be_chosen);
    RUN_TEST(the_microphone_is_silence_while_it_is_not_sent);
    RUN_TEST(old_sound_is_dropped_after_a_long_pause);
    RUN_TEST(a_rest_drops_old_sound_without_counting_it);
    return UNITY_END();
}

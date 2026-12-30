// The listening filter in the client: on the speaker alone, past neither the tap for the PC nor the sidetone
#include "client_test.h"

using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;
constexpr double kRms = kAmplitude / 1.41421356;

void same_sound(const std::vector<int16_t> &expected, const std::vector<int16_t> &sound) {
    TEST_ASSERT_EQUAL(expected.size(), sound.size());
    TEST_ASSERT_EQUAL_INT16_ARRAY(expected.data(), sound.data(), expected.size());
}

// Two boards that differ in the filter alone
struct Pair {
    Rig filtered;
    Rig plain;

    void run(uint32_t ms) {
        filtered.run(ms);
        plain.run(ms);
    }
    void connect(int tone_hz) {
        TEST_ASSERT_TRUE(filtered.connect_and_wait());
        TEST_ASSERT_TRUE(plain.connect_and_wait());
        radio_unit_set_tone(filtered.unit, tone_hz, kAmplitude);
        radio_unit_set_tone(plain.unit, tone_hz, kAmplitude);
        run(2000);
    }
};

void the_speaker_is_filtered_and_the_tap_is_not() {
    Pair rigs;
    rigs.connect(1500);
    same_sound(rigs.plain.speaker_sound(500), rigs.filtered.speaker_sound(500));
    TEST_ASSERT_TRUE(rigs.filtered.listen.set(500, 800));
    rigs.run(1500);
    printf("1500 Hz outside 500 to 800: speaker rms %.1f, tap %.0f\n", rigs.filtered.speaker_tone().rms,
           rigs.filtered.radio_tone().rms);
    TEST_ASSERT_LESS_THAN(kRms / 100, rigs.filtered.speaker_tone().rms);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rigs.filtered.radio_tone().rms);
    same_sound(rigs.plain.radio_sound(1000), rigs.filtered.radio_sound(1000));

    TEST_ASSERT_TRUE(rigs.filtered.listen.set(1300, 1700));
    rigs.run(1500);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rigs.filtered.speaker_tone().rms);

    rigs.filtered.listen.off();
    rigs.run(1500);
    same_sound(rigs.plain.speaker_sound(1000), rigs.filtered.speaker_sound(1000));
    same_sound(rigs.plain.radio_sound(1000), rigs.filtered.radio_sound(1000));
}

// While it replaces the sound, the speaker is what it is without a filter: not filtered, and not later
void the_sidetone_is_neither_filtered_nor_delayed() {
    Pair rigs;
    TEST_ASSERT_TRUE(rigs.filtered.listen.set(2000, 3000));
    rigs.connect(2500);
    rigs.filtered.contacts.straight = true;
    rigs.plain.contacts.straight = true;
    rigs.run(600);
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, rigs.filtered.speaker_tone(300).hz);
    TEST_ASSERT_GREATER_THAN(200.0, rigs.filtered.speaker_tone(300).rms);
    same_sound(rigs.plain.speaker_sound(400), rigs.filtered.speaker_sound(400));
    rigs.filtered.contacts.straight = false;
    rigs.plain.contacts.straight = false;
    rigs.run(3000);
    TEST_ASSERT_DOUBLE_WITHIN(15.0, 2500.0, rigs.filtered.speaker_tone().hz);
}

void the_filter_holds_over_calls_and_another_radio_unit() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.listen.set(500, 800));  // Before there is a connection
    const auto heard = [&rig](int hz) {
        radio_unit_set_tone(rig.unit, hz, kAmplitude);
        rig.run(2000);
        TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rig.radio_tone().rms);
        return rig.speaker_tone().rms;
    };
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_LESS_THAN(kRms / 100, heard(1500));
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, heard(650));
    rig.disconnect();
    rig.run(3000);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_LESS_THAN(kRms / 100, heard(1500));

    rig.disconnect();
    rig.run(3000);
    rig.replace_unit("another");
    rrc::ClientSettings settings = rig.settings();
    settings.password = {'a', 'n', 'o', 't', 'h', 'e', 'r'};
    TEST_ASSERT_TRUE(rig.session.configure(settings, rig.now));
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_LESS_THAN(kRms / 100, heard(1500));
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, heard(650));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_speaker_is_filtered_and_the_tap_is_not);
    RUN_TEST(the_sidetone_is_neither_filtered_nor_delayed);
    RUN_TEST(the_filter_holds_over_calls_and_another_radio_unit);
    return UNITY_END();
}

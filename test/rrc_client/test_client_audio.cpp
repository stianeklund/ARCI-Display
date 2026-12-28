// Sound both ways and the sidetone over it
#include <cmath>

#include "client_test.h"
#include "settings_model.h"

using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;
constexpr double kRms = kAmplitude / 1.41421356;

void print_tone(const char *what, const Rig::Tone &tone) {
    printf("%s: %.0f Hz, rms %.0f (sent %.0f)\n", what, tone.hz, tone.rms, kRms);
}

void the_radio_is_heard_on_our_speaker() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.run(2000);
    const Rig::Tone tone = rig.speaker_tone();
    print_tone("radio to speaker", tone);
    TEST_ASSERT_DOUBLE_WITHIN(7.0, 700.0, tone.hz);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, tone.rms);
    radio_unit_set_tone(rig.unit, 0, 0);
    rig.run(1500);
    TEST_ASSERT_LESS_THAN(100.0, rig.speaker_tone().rms);
}

void the_microphone_reaches_the_radio_only_with_ptt() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.microphone_hz = 1000;
    rig.run(3000);
    const Rig::Tone before = rig.unit_heard();
    print_tone("microphone without PTT", before);
    TEST_ASSERT_LESS_THAN(100.0, before.rms);

    rig.ptt(true);
    rig.run(2000);
    const Rig::Tone during = rig.unit_heard();
    print_tone("microphone with PTT", during);
    TEST_ASSERT_TRUE(rig.unit_ptt());
    TEST_ASSERT_DOUBLE_WITHIN(10.0, 1000.0, during.hz);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, during.rms);

    rig.ptt(false);
    rig.run(3000);
    const Rig::Tone after = rig.unit_heard();
    print_tone("microphone after PTT", after);
    TEST_ASSERT_LESS_THAN(100.0, after.rms);
}

void the_sidetone_replaces_the_received_audio() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 1500, kAmplitude);
    rig.run(1500);
    rig.contacts.straight = true;
    rig.run(600);
    const Rig::Tone keyed = rig.speaker_tone(250);
    printf("sidetone over received audio: %.0f Hz, rms %.0f\n", keyed.hz, keyed.rms);
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, keyed.hz);  // The keyer's sidetone
    TEST_ASSERT_GREATER_THAN(200.0, keyed.rms);
    rig.contacts.straight = false;
    rig.run(3000);
    TEST_ASSERT_DOUBLE_WITHIN(15.0, 1500.0, rig.speaker_tone().hz);
}

void the_sidetone_sounds_without_a_call() {
    Rig rig;
    rig.run(50);
    rig.contacts.straight = true;
    rig.run(600);
    const Rig::Tone keyed = rig.speaker_tone(250);
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, keyed.hz);  // The keyer's sidetone
    TEST_ASSERT_GREATER_THAN(200.0, keyed.rms);
    TEST_ASSERT_EQUAL(0, rig.to_unit.sent);
}

// As the engine hands the settings to the keyer
void the_straight_key_and_the_paddle_sound_at_the_set_pitch() {
    Rig rig;
    rrc::CommonSettings settings;
    const rrc::Cw of_radio = {.speed_wpm = 20, .pitch_hz = 700};
    const auto keyed_hz = [&rig](bool &contact) {
        contact = true;
        rig.run(150);
        const double hz = rig.speaker_tone(100).hz;
        contact = false;
        rig.run(1000);
        return hz;
    };
    rig.run(50);
    TEST_ASSERT_TRUE(rrc::set_value(settings, rrc::Setting::kSidetonePitchHz, 450));
    rig.keyer.configure(rrc::keyer_settings(settings, of_radio));
    TEST_ASSERT_DOUBLE_WITHIN(10.0, 450.0, keyed_hz(rig.contacts.straight));
    TEST_ASSERT_DOUBLE_WITHIN(10.0, 450.0, keyed_hz(rig.contacts.dash));
    TEST_ASSERT_TRUE(rrc::set_value(settings, rrc::Setting::kSidetonePitchHz, rrc::kSidetonePitchOfRadio));
    rig.keyer.configure(rrc::keyer_settings(settings, of_radio));
    TEST_ASSERT_DOUBLE_WITHIN(10.0, 700.0, keyed_hz(rig.contacts.straight));
    TEST_ASSERT_DOUBLE_WITHIN(10.0, 700.0, keyed_hz(rig.contacts.dash));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_radio_is_heard_on_our_speaker);
    RUN_TEST(the_microphone_reaches_the_radio_only_with_ptt);
    RUN_TEST(the_sidetone_replaces_the_received_audio);
    RUN_TEST(the_sidetone_sounds_without_a_call);
    RUN_TEST(the_straight_key_and_the_paddle_sound_at_the_set_pitch);
    return UNITY_END();
}

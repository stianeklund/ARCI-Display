// Sound both ways and the sidetone over it
#include <cmath>

#include "client_test.h"
#include "gain_ramp.h"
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

// The tap is what goes to the PC: the radio alone, at a level of its own
void the_tap_has_the_radio_with_the_speaker_off() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.session.set_speaker_volume(0);
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.run(2000);
    TEST_ASSERT_LESS_THAN(1.0, rig.speaker_tone().rms);
    TEST_ASSERT_DOUBLE_WITHIN(7.0, 700.0, rig.radio_tone().hz);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rig.radio_tone().rms);
}

// At every step the speaker is the tap times the volume, to the bit: the tap is taken before it and changes nothing
void the_speaker_volume_does_not_reach_the_tap() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    for (const uint8_t step : {rrc::kVolumeSteps, uint8_t{8}}) {
        rig.session.set_speaker_volume(step);
        rig.run(2000);
        TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rig.radio_tone().rms);
        const std::vector<int16_t> speaker = rig.speaker_sound(500);
        std::vector<int16_t> scaled = rig.radio_sound(500);
        for (int16_t &sample : scaled) {
            sample = static_cast<int16_t>(sample * rrc::volume_gain(step) >> 15);
        }
        TEST_ASSERT_EQUAL_INT16_ARRAY(scaled.data(), speaker.data(), speaker.size());
    }
}

// At every step the PC gets the tap times its volume, to the bit, and the speaker and the tap stay as they are. At 20
// the PC has the tap itself
void the_pc_volume_reaches_the_pc_alone() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.session.set_speaker_volume(12);
    for (const uint8_t step : {rrc::kVolumeSteps, uint8_t{8}, uint8_t{0}, rrc::kVolumeSteps}) {
        rig.session.set_pc_volume(step);
        rig.run(2000);
        TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rig.radio_tone().rms);
        const std::vector<int16_t> tap = rig.radio_sound(500);
        std::vector<int16_t> pc = tap, speaker = tap;
        for (size_t i = 0; i < tap.size(); ++i) {
            pc[i] = static_cast<int16_t>(tap[i] * rrc::volume_gain(step) >> 15);
            speaker[i] = static_cast<int16_t>(tap[i] * rrc::volume_gain(12) >> 15);
        }
        TEST_ASSERT_EQUAL_INT16_ARRAY(pc.data(), rig.pc_sound(500).data(), pc.size());
        TEST_ASSERT_EQUAL_INT16_ARRAY(speaker.data(), rig.speaker_sound(500).data(), speaker.size());
    }
}

// The PC's sidetone has its own level: the same sample for sample with the radio's sound to the PC off
void the_pc_volume_leaves_the_sidetone_of_the_pc() {
    Rig changed;
    Rig same;
    changed.session.set_pc_volume(0);
    for (Rig *rig : {&changed, &same}) {
        TEST_ASSERT_TRUE(rig->connect_and_wait());
        radio_unit_set_tone(rig->unit, 1500, kAmplitude);
        rig->sidetone.set_pc(16);
        rig->run(1500);
        rig->contacts.straight = true;
        rig->run(600);
    }
    const std::vector<int16_t> expected = same.pc_sound(400);
    TEST_ASSERT_EQUAL_INT16_ARRAY(expected.data(), changed.pc_sound(400).data(), expected.size());
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, changed.pc_tone(250).hz);
    TEST_ASSERT_GREATER_THAN(200.0, changed.pc_tone(250).rms);
}

void the_tap_holds_no_sidetone() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 1500, kAmplitude);
    rig.run(1500);
    rig.contacts.straight = true;
    rig.run(600);
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, rig.speaker_tone(250).hz);
    TEST_ASSERT_DOUBLE_WITHIN(15.0, 1500.0, rig.radio_tone(250).hz);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rig.radio_tone(250).rms);
}

void the_tap_is_silent_without_a_call() {
    Rig rig;
    rig.run(50);
    rig.contacts.straight = true;
    rig.run(600);
    TEST_ASSERT_GREATER_THAN(200.0, rig.speaker_tone(250).rms);
    TEST_ASSERT_LESS_THAN(1.0, rig.radio_tone(250).rms);
}

// Four combinations of the display's sidetone and the PC's: each side has the tone at its own level, or what it had
void the_speaker_and_the_pc_have_the_sidetone_each_by_itself() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 1500, kAmplitude);
    rig.run(1500);
    for (const bool speaker_on : {false, true}) {
        for (const bool pc_on : {false, true}) {
            rig.sidetone.set_speaker(speaker_on ? 20 : 0);
            rig.sidetone.set_pc(pc_on ? 16 : 0);
            rig.contacts.straight = false;
            rig.run(3000);
            TEST_ASSERT_DOUBLE_WITHIN(15.0, 1500.0, rig.speaker_tone(250).hz);  // No key: the radio alone
            TEST_ASSERT_DOUBLE_WITHIN(15.0, 1500.0, rig.radio_tone(250).hz);
            rig.contacts.straight = true;
            rig.run(600);
            TEST_ASSERT_DOUBLE_WITHIN(20.0, speaker_on ? 600.0 : 1500.0, rig.speaker_tone(250).hz);
            TEST_ASSERT_DOUBLE_WITHIN(20.0, pc_on ? 600.0 : 1500.0, rig.radio_tone(250).hz);
        }
    }
    // Both on: 4 steps are 10 dB
    TEST_ASSERT_DOUBLE_WITHIN(0.01, 0.3162, rig.radio_tone(250).rms / rig.speaker_tone(250).rms);
}

void the_same_without_a_call() {
    for (const bool speaker_on : {false, true}) {
        for (const bool pc_on : {false, true}) {
            Rig rig;
            rig.sidetone.set_speaker(speaker_on ? 20 : 0);
            rig.sidetone.set_pc(pc_on ? 20 : 0);
            rig.run(50);
            TEST_ASSERT_LESS_THAN(1.0, rig.radio_tone(20).rms);
            rig.contacts.straight = true;
            rig.run(600);
            TEST_ASSERT_EQUAL(speaker_on, rig.speaker_tone(250).rms > 200.0);
            TEST_ASSERT_EQUAL(pc_on, rig.radio_tone(250).rms > 200.0);
            TEST_ASSERT_EQUAL(!speaker_on, rig.speaker_tone(250).rms < 1.0);
            TEST_ASSERT_EQUAL(!pc_on, rig.radio_tone(250).rms < 1.0);
        }
    }
}

// Sample for sample what it is when the display's volume stays
void the_displays_volume_leaves_the_sidetone_of_the_pc() {
    Rig changed;
    Rig same;
    for (Rig *rig : {&changed, &same}) {
        rig->sidetone.set_pc(16);
        rig->run(50);
        rig->contacts.straight = true;
        rig->run(300);
    }
    for (const uint8_t volume : {uint8_t{8}, uint8_t{0}}) {
        changed.sidetone.set_speaker(volume);
        changed.run(300);
        same.run(300);
        const std::vector<int16_t> expected = same.radio_sound(300);
        TEST_ASSERT_EQUAL_INT16_ARRAY(expected.data(), changed.radio_sound(300).data(), expected.size());
    }
    TEST_ASSERT_GREATER_THAN(200.0, changed.radio_tone(250).rms);
    TEST_ASSERT_LESS_THAN(1.0, changed.speaker_tone(250).rms);
}

// For the USB log line, which must not take the longest gap away from the call test
void reading_the_receive_counts_leaves_the_longest_gap() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.run(1000);
    const rrc::ReceiveStats counts = rig.session.receive_counts();
    const rrc::ReceiveStats taken = rig.session.take_receive_stats();
    TEST_ASSERT_GREATER_THAN(0u, counts.frames);
    TEST_ASSERT_EQUAL(taken.frames, counts.frames);
    TEST_ASSERT_EQUAL(0, counts.longest_gap_ms);
    TEST_ASSERT_GREATER_THAN(0u, taken.longest_gap_ms);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_radio_is_heard_on_our_speaker);
    RUN_TEST(the_microphone_reaches_the_radio_only_with_ptt);
    RUN_TEST(the_sidetone_replaces_the_received_audio);
    RUN_TEST(the_sidetone_sounds_without_a_call);
    RUN_TEST(the_straight_key_and_the_paddle_sound_at_the_set_pitch);
    RUN_TEST(the_tap_has_the_radio_with_the_speaker_off);
    RUN_TEST(the_speaker_volume_does_not_reach_the_tap);
    RUN_TEST(the_pc_volume_reaches_the_pc_alone);
    RUN_TEST(the_pc_volume_leaves_the_sidetone_of_the_pc);
    RUN_TEST(the_tap_holds_no_sidetone);
    RUN_TEST(the_tap_is_silent_without_a_call);
    RUN_TEST(the_speaker_and_the_pc_have_the_sidetone_each_by_itself);
    RUN_TEST(the_same_without_a_call);
    RUN_TEST(the_displays_volume_leaves_the_sidetone_of_the_pc);
    RUN_TEST(reading_the_receive_counts_leaves_the_longest_gap);
    return UNITY_END();
}

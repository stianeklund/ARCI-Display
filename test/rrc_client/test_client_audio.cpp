// Sound both ways, the sidetone over it, and codings that cannot be played
#include <cmath>
#include <vector>

#include "client_test.h"
#include "voice.h"

using rrc::ClientReason;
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
    const Rig::Tone keyed = rig.speaker_tone(2000);
    printf("sidetone over received audio: %.0f Hz, rms %.0f\n", keyed.hz, keyed.rms);
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 700.0, keyed.hz);  // The keyer's sidetone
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
    const Rig::Tone keyed = rig.speaker_tone(2000);
    TEST_ASSERT_DOUBLE_WITHIN(20.0, 700.0, keyed.hz);  // The keyer's sidetone
    TEST_ASSERT_GREATER_THAN(200.0, keyed.rms);
    TEST_ASSERT_EQUAL(0, rig.to_unit.sent);
}

void only_8_khz_codings_are_taken() {
    for (const int quality : {0, 1, 2, 12}) {
        TEST_ASSERT_TRUE(rrc::Voice::supported_quality(quality));
    }
    for (const int quality : {-1, 3, 6, 8, 9, 13, 14, 200}) {
        TEST_ASSERT_FALSE(rrc::Voice::supported_quality(quality));
    }
}

// Each side sends the coding of its own setting: the radio unit 2 (16 bit linear, 8 kHz), we 0 (A-law). A frame of
// another rate is made from one of the unit's
void a_frame_of_another_rate_is_reported_and_not_played() {
    Rig rig;
    std::vector<uint8_t> frame, ours;
    rig.to_unit.drop = [&](const sim::Packet &packet) {
        if (packet.port == 13001 && packet.data.size() > 100) {
            ours = packet.data;
        }
        return false;
    };
    rig.to_client.drop = [&](const sim::Packet &packet) {
        if (packet.port == 13001 && packet.data.size() > 100) {
            frame = packet.data;
        }
        return false;
    };
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_FALSE(frame.empty());
    TEST_ASSERT_EQUAL(102, frame[1] & 0x7f);
    rig.ptt(true);
    rig.run(500);
    rig.ptt(false);
    TEST_ASSERT_FALSE(ours.empty());
    TEST_ASSERT_EQUAL(100, ours[1] & 0x7f);
    rig.run(2000);

    rig.to_client.drop = [](const sim::Packet &packet) { return packet.port == 13001; };
    rig.run(1000);
    TEST_ASSERT_LESS_THAN(100.0, rig.speaker_tone().rms);
    frame[1] = 106;  // A-law at 16 kHz
    for (int i = 0; i < 20; ++i) {
        frame[3] = static_cast<uint8_t>(frame[3] + 1);
        rig.session.datagram(rrc::SocketKind::kRtp, rig::kUnitAddress, 13001, frame, rig.now);
        rig.run(20);
    }
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kUnsupportedAudio), static_cast<int>(rig.session.reason()));
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_LESS_THAN(100.0, rig.speaker_tone(800).rms);

    rig.to_client.drop = nullptr;
    rig.run(1000);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_radio_is_heard_on_our_speaker);
    RUN_TEST(the_microphone_reaches_the_radio_only_with_ptt);
    RUN_TEST(the_sidetone_replaces_the_received_audio);
    RUN_TEST(the_sidetone_sounds_without_a_call);
    RUN_TEST(only_8_khz_codings_are_taken);
    RUN_TEST(a_frame_of_another_rate_is_reported_and_not_played);
    return UNITY_END();
}

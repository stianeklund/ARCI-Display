// The codings of the radio unit at 8, 12, 16 and 24 kHz: followed without a setting here, both ways, between calls and
// during one. Our speaker is at 48 kHz whatever the coding
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "client_test.h"

using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;
constexpr double kRms = kAmplitude / 1.41421356;
constexpr uint32_t kSpeakerRate = 48000;
constexpr unsigned kRtpPort = 13001;

// By "Audio quality" 0..13: A-law, 12 bit and 16 bit at 8, 12, 16 and 24 kHz, then ADPCM at 8 and 16 kHz
constexpr unsigned kRates[] = {8000,  8000,  8000,  12000, 12000, 12000, 16000,
                               16000, 16000, 24000, 24000, 24000, 8000,  16000};
constexpr unsigned kFirstAdpcm = 12;

// Payload type of the latest sound frame each way
struct Codings {
    explicit Codings(Rig &rig) {
        watch(rig.to_unit, ours);
        watch(rig.to_client, unit);
    }
    static void watch(sim::Channel &channel, int &coding) {
        channel.drop = [&coding](const sim::Packet &packet) {
            if (packet.port == kRtpPort && packet.data.size() > 40) {  // Not the keep-alives
                coding = packet.data[1] & 0x7f;
            }
            return false;
        };
    }
    int ours = 0;
    int unit = 0;
};

// Well inside the band, and high enough that the sound of 8 kHz filters would not carry it at a higher rate. ADPCM
// follows low tones only
unsigned tone_for(unsigned quality) {
    return quality >= kFirstAdpcm ? 700 : kRates[quality] * 3 / 10;
}

void check_tone(const char *what, unsigned quality, const Rig::Tone &tone, unsigned hz) {
    printf("quality %2u, %5u Hz, %s: %.0f Hz, rms %.0f (sent %u Hz, rms %.0f)\n", quality, kRates[quality], what,
           tone.hz, tone.rms, hz, kRms);
    TEST_ASSERT_DOUBLE_WITHIN(hz * 0.01, hz, tone.hz);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, tone.rms);
}

void hear_the_radio(Rig &rig, unsigned quality) {
    const unsigned hz = tone_for(quality);
    radio_unit_set_tone(rig.unit, hz, kAmplitude);
    rig.run(1500);
    check_tone("to the speaker", quality, rig.speaker_tone(), hz);
}

void talk_to_the_radio(Rig &rig, const Codings &codings, unsigned quality) {
    const unsigned hz = tone_for(quality);
    rig.microphone_hz = static_cast<int>(hz);
    rig.microphone_amplitude = kAmplitude;
    rig.ptt(true);
    rig.run(1500);
    TEST_ASSERT_TRUE(rig.unit_ptt());
    check_tone("to the radio", quality, rig.unit_heard(), hz);
    TEST_ASSERT_EQUAL(100 + quality, codings.ours);  // What the radio unit expects
    TEST_ASSERT_EQUAL(100 + quality, codings.unit);
    rig.ptt(false);
    rig.run(1000);
    TEST_ASSERT_FALSE(rig.unit_ptt());
}

void every_coding_both_ways() {
    for (unsigned quality = 0; quality < std::size(kRates); ++quality) {
        Rig rig;
        const Codings codings(rig);
        radio_unit_set_audio_quality(rig.unit, quality);
        TEST_ASSERT_TRUE(rig.connect_and_wait());
        TEST_ASSERT_EQUAL(kRates[quality], radio_unit_rate_hz(rig.unit));
        hear_the_radio(rig, quality);
        talk_to_the_radio(rig, codings, quality);
    }
}

void the_rate_follows_from_one_call_to_the_next() {
    Rig rig;
    const Codings codings(rig);
    for (const unsigned quality : {2u, 8u, 11u, 0u}) {
        radio_unit_set_audio_quality(rig.unit, quality);
        TEST_ASSERT_TRUE(rig.connect_and_wait());
        hear_the_radio(rig, quality);
        talk_to_the_radio(rig, codings, quality);
        rig.disconnect();
        rig.run(3000);
        TEST_ASSERT_FALSE(rig.in_call());
    }
}

void the_rate_follows_during_a_call() {
    Rig rig;
    const Codings codings(rig);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.run(1000);
    for (const unsigned quality : {8u, 11u, 4u, 13u, 2u}) {
        // The change itself may leave a gap, but no burst
        radio_unit_set_audio_quality(rig.unit, quality);
        int peak = 0;
        for (int i = 0; i < 10; ++i) {
            rig.run(100);
            for (const int16_t sample : rig.speaker_sound(100)) {
                peak = std::max(peak, std::abs(static_cast<int>(sample)));
            }
        }
        TEST_ASSERT_LESS_THAN(kAmplitude * 11 / 10, peak);
        hear_the_radio(rig, quality);
        talk_to_the_radio(rig, codings, quality);
        radio_unit_set_tone(rig.unit, 700, kAmplitude);
        rig.run(500);
    }

    // With PTT held
    rig.microphone_hz = 700;
    rig.ptt(true);
    rig.run(1000);
    for (const unsigned quality : {10u, 2u, 7u, 0u}) {
        radio_unit_set_audio_quality(rig.unit, quality);
        // The radio unit's next keep-alive tells, within a second
        for (int i = 0; i < 2500; ++i) {
            rig.step();
            TEST_ASSERT_TRUE_MESSAGE(rig.unit_ptt(), "PTT dropped at a change of rate");
        }
        check_tone("to the radio, PTT held", quality, rig.unit_heard(), 700);
        TEST_ASSERT_EQUAL(100 + quality, codings.ours);
    }
}

// The sidetone is put in past the converter: a change of the call's rate does not touch it
void the_sidetone_goes_on_through_a_change_of_rate() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 1500, kAmplitude);
    rig.run(1000);
    rig.contacts.straight = true;
    rig.run(100);  // The fade-in is over
    for (const unsigned quality : {11u, 4u, 2u}) {
        radio_unit_set_audio_quality(rig.unit, quality);
        rig.run(250);
    }
    const std::vector<int16_t> sound = rig.speaker_sound(750);
    rig.contacts.straight = false;

    int peak = 0;
    for (const int16_t sample : sound) {
        peak = std::max(peak, std::abs(static_cast<int>(sample)));
    }
    TEST_ASSERT_GREATER_THAN(200, peak);
    // A sine of 600 Hz, the keyer's, moves no faster than this from one sample to the next
    const double steepest = peak * 2 * 3.14159265358979 * 600 / kSpeakerRate * 1.05 + 2;
    constexpr size_t kPeriod = kSpeakerRate / 600 + 1;
    for (size_t i = 1; i < sound.size(); ++i) {
        TEST_ASSERT_LESS_THAN_MESSAGE(steepest, std::abs(sound[i] - sound[i - 1]), "click in the sidetone");
    }
    for (size_t at = 0; at + kPeriod <= sound.size(); at += kPeriod) {
        int in_period = 0;
        for (size_t i = 0; i < kPeriod; ++i) {
            in_period = std::max(in_period, std::abs(static_cast<int>(sound[at + i])));
        }
        TEST_ASSERT_GREATER_THAN_MESSAGE(peak * 95 / 100, in_period, "gap in the sidetone");
    }
}

// A packet holds less time at a higher rate. The jitter buffer keeps its time all the same
void the_jitter_buffer_keeps_its_time_at_a_higher_rate() {
    for (const unsigned quality : {2u, 8u, 11u}) {
        Rig rig;
        radio_unit_set_audio_quality(rig.unit, quality);
        TEST_ASSERT_TRUE(rig.connect_and_wait());
        rig.to_client.link = {.delay_ms = 20, .jitter_ms = 30};
        radio_unit_set_tone(rig.unit, 700, kAmplitude);
        rig.run(3000);
        unsigned broken = 0;
        for (int second = 0; second < 30; ++second) {
            rig.run(1000);
            broken += rig::broken_pieces(rig.speaker_sound(1000), kAmplitude);
        }
        printf("quality %u, 30 ms of jitter: %u of 1500 pieces of 20 ms broken\n", quality, broken);
        TEST_ASSERT_LESS_OR_EQUAL(15, broken);
    }
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(every_coding_both_ways);
    RUN_TEST(the_rate_follows_from_one_call_to_the_next);
    RUN_TEST(the_rate_follows_during_a_call);
    RUN_TEST(the_sidetone_goes_on_through_a_change_of_rate);
    RUN_TEST(the_jitter_buffer_keeps_its_time_at_a_higher_rate);
    return UNITY_END();
}

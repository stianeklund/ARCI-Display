// Receive only: with transmit off nothing this unit does or is told may key the radio
#include "client_test.h"

using rig::contains;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

void stays_in_receive(Rig &rig, uint32_t ms, const char *what) {
    while (ms-- != 0) {
        rig.step();
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt() || rig.unit_key(), what);
    }
}

void the_contacts_and_the_microphone_do_nothing() {
    Rig rig({.transmit = false});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.microphone_hz = 1000;
    rig.ptt(true);
    stays_in_receive(rig, 3000, "the PTT contact keyed the radio");
    TEST_ASSERT_LESS_THAN(100.0, rig.unit_heard().rms);
    TEST_ASSERT_FALSE(rig.session.sends_microphone());

    rig.contacts.straight = true;
    stays_in_receive(rig, 1000, "the key keyed the radio");
    TEST_ASSERT_GREATER_THAN(100.0, rig.speaker_tone().rms);  // The sidetone
    TEST_ASSERT_LESS_THAN(100.0, rig.unit_heard().rms);
    rig.contacts.straight = false;
    rig.contacts.dot = true;
    stays_in_receive(rig, 2000, "the paddle keyed the radio");
    rig.contacts.dot = false;
    stays_in_receive(rig, 1000, "keyed afterwards");
    TEST_ASSERT_TRUE(rig.in_call());
}

// Long keying with the sidetone alone must not look like a dead unit to the radio unit: its audio goes on
void keying_does_not_stop_our_frames() {
    Rig rig({.transmit = false});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.contacts.straight = true;
    rig.run(1000);
    const size_t before = rig.to_unit.sent_to[13001];
    stays_in_receive(rig, 3000, "the key keyed the radio");
    TEST_ASSERT_GREATER_OR_EQUAL(2, rig.to_unit.sent_to[13001] - before);
}

// Nor at another coding of the radio unit, changed during the call
void no_rate_lets_anything_key_the_radio() {
    Rig rig({.transmit = false});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.microphone_hz = 1000;
    for (const unsigned quality : {8u, 11u, 4u, 2u}) {
        radio_unit_set_audio_quality(rig.unit, quality);
        rig.ptt(true);
        stays_in_receive(rig, 1500, "the PTT contact keyed the radio");
        rig.ptt(false);
        rig.contacts.straight = true;
        stays_in_receive(rig, 800, "the key keyed the radio");
        rig.contacts.straight = false;
        stays_in_receive(rig, 1000, "keyed afterwards");
        TEST_ASSERT_LESS_THAN(100.0, rig.unit_heard().rms);
    }
    TEST_ASSERT_TRUE(rig.in_call());
}

void no_cat_command_keys_the_radio() {
    Rig rig({.transmit = false});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.microphone_hz = 1000;
    for (const size_t chunk : {1, 3, 1000}) {
        radio_unit_take_cat(rig.unit);
        rig.cat("TX;TX0;tx1;TX2;KY CQ TEST                 ;PB1;AC111;CA1;VX1;EX076000001;", chunk);
        stays_in_receive(rig, 1500, "a CAT command keyed the radio");
        TEST_ASSERT_EQUAL_STRING("", rig::radio_cat(rig).c_str());
    }
    TEST_ASSERT_LESS_THAN(100.0, rig.unit_heard().rms);
    // The rest of CAT is as ever
    rig.take_cat();
    rig.cat("TX0;ID;TX1;FA;", 1);
    rig.run(500);
    TEST_ASSERT_EQUAL_STRING("ID;FA;", rig::radio_cat(rig).c_str());
    TEST_ASSERT_EQUAL_STRING("ID020;FA00014074000;", rig::display_cat(rig).c_str());
    rig.cat("RRM1;");
    rig.run(500);
    TEST_ASSERT_TRUE(contains(rig.take_cat(), "RRM11;"));
    bool said = false;
    for (const std::string &line : rig.logs) {
        said = said || contains(line, "receive only");
    }
    TEST_ASSERT_TRUE(said);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_contacts_and_the_microphone_do_nothing);
    RUN_TEST(keying_does_not_stop_our_frames);
    RUN_TEST(no_rate_lets_anything_key_the_radio);
    RUN_TEST(no_cat_command_keys_the_radio);
    return UNITY_END();
}

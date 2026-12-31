// Settings that change while the client runs: another radio unit, and what holds at once or from the next call
#include <algorithm>

#include "client_test.h"
#include "gain_ramp.h"

using rrc::ClientReason;
using rrc::ClientSettings;
using rrc::ClientState;
using rig::contains;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;

void name(ClientSettings &settings, const char *host) {
    settings.host = {};
    std::snprintf(settings.host.data(), settings.host.size(), "%s", host);
}

void password(ClientSettings &settings, const char *text) {
    settings.password = {};
    std::snprintf(settings.password.data(), settings.password.size(), "%s", text);
}

bool start_call(Rig &rig) {
    rig.connect();
    if (rig.run_until([&] { return rig.in_call(); }, 15000) < 0) {
        return false;
    }
    rig.run(2000);
    return true;
}

void end_call(Rig &rig) {
    rig.disconnect();
    rig.run(4000);
}

// Without a radio unit nothing goes out, and one given later is called without a restart
void a_radio_unit_given_after_the_start() {
    Rig rig({.host = "", .password = ""});
    std::string sip;
    rig::sniff(rig.to_unit, 13000, sip);
    rig.network_up();
    rig.run(1000);
    rig.connect();
    rig.run(3000);
    TEST_ASSERT_TRUE(rig.session.state() == ClientState::kIdle);
    TEST_ASSERT_EQUAL_UINT(0, rig.resolves);
    TEST_ASSERT_EQUAL_size_t(0, rig.to_unit.sent);
    TEST_ASSERT_TRUE(rig.statuses.empty());

    ClientSettings settings = rig.settings();
    name(settings, "10.0.0.2");
    password(settings, rig::kPassword);
    TEST_ASSERT_TRUE(rig.session.configure(settings, rig.now));
    TEST_ASSERT_TRUE(start_call(rig));
    TEST_ASSERT_FALSE(rig.unit_ptt());
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 1000, rig.unit_ptt());
}

// While a connection is wanted or up the radio unit cannot be changed, so PTT cannot end up at another one
void no_other_radio_unit_while_connected() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.session.configurable());
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    ClientSettings settings = rig.settings();
    name(settings, "other.example");
    TEST_ASSERT_FALSE(rig.session.configurable());
    TEST_ASSERT_FALSE(rig.session.configure(settings, rig.now));
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 1000, rig.unit_ptt());
    TEST_ASSERT_TRUE(rig.in_call());
    rig.ptt(false);

    // Also not after a wrong password, until the user disconnects
    rig.disconnect();
    rig.run(4000);
    ClientSettings wrong = rig.settings();
    password(wrong, "not-it");
    TEST_ASSERT_TRUE(rig.session.configure(wrong, rig.now));
    rig.connect();
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kWrongPassword);
    TEST_ASSERT_FALSE(rig.session.configure(rig.settings(), rig.now));
    rig.disconnect();
    rig.run(1000);
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kWrongPassword);
    TEST_ASSERT_TRUE(rig.session.configure(rig.settings(), rig.now));
    TEST_ASSERT_TRUE(start_call(rig));
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kNone);
}

// The lookup of the radio unit before is still running when the next one is wanted: its answer is not used
void an_answer_for_the_radio_unit_before_is_dropped() {
    Rig rig({.host = "home.example"});
    std::string sip;
    rig::sniff(rig.to_unit, 13000, sip);
    rig.resolver_delay_ms = 3000;
    rig.network_up();
    rig.run(1000);
    rig.connect();
    rig.run(200);
    rig.disconnect();
    rig.run(200);
    ClientSettings settings = rig.settings();
    name(settings, "main.example");
    TEST_ASSERT_TRUE(rig.session.configure(settings, rig.now));
    rig.connect();
    rig.run(3000);  // The answer for home.example came
    TEST_ASSERT_TRUE(sip.empty());
    TEST_ASSERT_EQUAL_STRING("main.example", rig.asked_host.c_str());
    TEST_ASSERT_EQUAL_UINT(2, rig.resolves);
    ASSERT_WITHIN_MS(rig, 10000, rig.in_call());
    TEST_ASSERT_TRUE(contains(sip, "INVITE sip:"));
    TEST_ASSERT_FALSE(contains(sip, "home.example"));
}

// Setting up another radio unit does not let go of a key that is held for the local sidetone
void keying_goes_on_through_a_change_of_radio_unit() {
    Rig rig;
    rig.network_up();
    rig.run(1000);
    rig.contacts.straight = true;
    rig.run(100);
    ClientSettings settings = rig.settings();
    name(settings, "other.example");
    TEST_ASSERT_TRUE(rig.session.configure(settings, rig.now));
    rig.run(100);
    TEST_ASSERT_EQUAL_size_t(1, rig.key_events.size());  // Still down
    TEST_ASSERT_TRUE(rig.speaker_tone(50).rms > 100);
}

// In a call, while the paddle sends: every element arrives whole and the key is left up
void settings_that_change_while_keying() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.contacts.dot = true;
    for (int i = 0; i < 40; ++i) {
        rig.run(37);
        rig.session.set_speaker_volume(static_cast<uint8_t>(i % 21));
        rig.session.set_call_options(i % 2 != 0 ? 600 : 30, rrc::jitter_packets(i % 2 != 0 ? 40 : 160, 20), rig.now);
        rig.keyer.configure({.speed_wpm = static_cast<uint8_t>(i % 2 != 0 ? 40 : 10),
                             .key_delay_ms = static_cast<uint8_t>(i % 2 != 0 ? 0 : 250)});
    }
    rig.contacts.dot = false;
    rig.run(2000);
    TEST_ASSERT_TRUE(rig.key_events.size() >= 4);
    TEST_ASSERT_EQUAL_size_t(0, rig.key_events.size() % 2);
    for (size_t i = 0; i < rig.key_events.size(); i += 2) {
        TEST_ASSERT_TRUE(rig.key_events[i].second);
        TEST_ASSERT_FALSE(rig.key_events[i + 1].second);
        TEST_ASSERT_GREATER_OR_EQUAL(30, rig.key_events[i + 1].first - rig.key_events[i].first);
    }
    TEST_ASSERT_FALSE(rig.unit_key());
    TEST_ASSERT_TRUE(rig.in_call());
}

void the_speaker_volume_is_the_radios_sound_in_steps_of_2_5_db() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.run(1000);
    const double full = rig.speaker_tone().rms;
    TEST_ASSERT_TRUE(full > 1000);
    rig.session.set_speaker_volume(12);  // 20 dB down
    rig.run(600);
    TEST_ASSERT_DOUBLE_WITHIN(full * 0.01, full * 0.1, rig.speaker_tone().rms);
    rig.session.set_speaker_volume(0);
    rig.run(600);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig.speaker_tone().rms);
    rig.session.set_speaker_volume(20);
    rig.run(600);
    TEST_ASSERT_DOUBLE_WITHIN(full * 0.01, full, rig.speaker_tone().rms);
}

void the_pc_volume_is_the_radios_sound_to_the_pc_in_steps_of_2_5_db() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.run(1000);
    const double full = rig.pc_tone().rms;
    const double speaker = rig.speaker_tone().rms;
    TEST_ASSERT_TRUE(full > 1000);
    rig.session.set_pc_volume(12);  // 20 dB down
    rig.run(600);
    TEST_ASSERT_DOUBLE_WITHIN(full * 0.01, full * 0.1, rig.pc_tone().rms);
    TEST_ASSERT_DOUBLE_WITHIN(speaker * 0.01, speaker, rig.speaker_tone().rms);
    rig.session.set_pc_volume(0);
    rig.run(600);
    TEST_ASSERT_EQUAL_DOUBLE(0.0, rig.pc_tone().rms);
    TEST_ASSERT_DOUBLE_WITHIN(speaker * 0.01, speaker, rig.speaker_tone().rms);
    rig.session.set_pc_volume(20);
    rig.run(600);
    TEST_ASSERT_DOUBLE_WITHIN(full * 0.01, full, rig.pc_tone().rms);
}

void the_status_tells_the_coding_and_keeps_the_last_error() {
    Rig rig;
    TEST_ASSERT_EQUAL_UINT32(0, rig.session.status().coding_rate_hz);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_EQUAL_UINT32(radio_unit_rate_hz(rig.unit), rig.session.status().coding_rate_hz);
    radio_unit_set_audio_quality(rig.unit, 13);
    rig.run(2000);
    TEST_ASSERT_EQUAL_UINT32(radio_unit_rate_hz(rig.unit), rig.session.status().coding_rate_hz);
    TEST_ASSERT_EQUAL_UINT32(rig.session.status().coding_rate_hz, rig.statuses.back().coding_rate_hz);

    rig.network_down();
    TEST_ASSERT_TRUE(rig.session.status().reason == ClientReason::kNetworkDown);
    TEST_ASSERT_EQUAL_UINT32(0, rig.session.status().coding_rate_hz);
    end_call(rig);
    TEST_ASSERT_TRUE(rig.session.status().reason == ClientReason::kNone);
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kNetworkDown);
    TEST_ASSERT_TRUE(rig.statuses.back().last_error == ClientReason::kNetworkDown);
    radio_unit_restart(rig.unit);
    rig.network_up();
    rig.run(1000);
    TEST_ASSERT_TRUE(start_call(rig));
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kNone);
}

// The display calls a connection lost while the client calls again, so a new one must not bring the fault before along
void a_new_connection_starts_without_the_last_error() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.network_down();
    end_call(rig);
    rig.network_up();
    rig.run(1000);
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kNetworkDown);  // Still told while off
    rig.connect();
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kNone);
    // Asked for again while it is wanted, the fault stays
    rig.network_down();
    rig.connect();
    TEST_ASSERT_TRUE(rig.session.status().last_error == ClientReason::kNetworkDown);
}

void a_shorter_time_limit_holds_at_once() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.ptt(true);
    rig.run(40'000);
    TEST_ASSERT_TRUE(rig.unit_ptt());
    rig.session.set_call_options(30, rrc::jitter_packets(60, 20), rig.now);
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    TEST_ASSERT_TRUE(rig.session.reason() == ClientReason::kTxLimit);
    ASSERT_WITHIN_MS(rig, 1000, !rig.unit_ptt());
}

// From the unit's tone starting to our speaker
int sound_delay(Rig &rig) {
    radio_unit_set_tone(rig.unit, 0, 0);
    rig.run(2000);
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    return rig.run_until([&] { return rig.speaker_tone(5).rms > 1000; }, 1000);
}

void another_jitter_buffer_holds_from_the_next_call() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    const int before = sound_delay(rig);
    rig.session.set_call_options(300, rrc::jitter_packets(160, 20), rig.now);
    const int same_call = sound_delay(rig);
    TEST_ASSERT_INT_WITHIN(25, before, same_call);
    end_call(rig);
    TEST_ASSERT_TRUE(start_call(rig));
    const int next_call = sound_delay(rig);
    printf("sound delay with 60 ms of jitter buffer %d ms, in the same call after 160 was set %d, in the next %d\n",
           before, same_call, next_call);
    TEST_ASSERT_INT_WITHIN(30, before + 100, next_call);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(a_radio_unit_given_after_the_start);
    RUN_TEST(no_other_radio_unit_while_connected);
    RUN_TEST(an_answer_for_the_radio_unit_before_is_dropped);
    RUN_TEST(keying_goes_on_through_a_change_of_radio_unit);
    RUN_TEST(settings_that_change_while_keying);
    RUN_TEST(the_speaker_volume_is_the_radios_sound_in_steps_of_2_5_db);
    RUN_TEST(the_pc_volume_is_the_radios_sound_to_the_pc_in_steps_of_2_5_db);
    RUN_TEST(the_status_tells_the_coding_and_keeps_the_last_error);
    RUN_TEST(a_new_connection_starts_without_the_last_error);
    RUN_TEST(a_shorter_time_limit_holds_at_once);
    RUN_TEST(another_jitter_buffer_holds_from_the_next_call);
    return UNITY_END();
}

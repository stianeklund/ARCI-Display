// PTT by CAT, the transmit time limit, and that nothing of it outlasts the release rules
#include "client_test.h"

using rrc::ClientReason;
using rrc::ClientState;
using rig::contains;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint32_t kLimitMs = 5000;

void stays_in_receive(Rig &rig, uint32_t ms, const char *what) {
    while (ms-- != 0) {
        rig.step();
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt(), what);
    }
}

void stays_keyed(Rig &rig, uint32_t ms, const char *what) {
    while (ms-- != 0) {
        rig.step();
        TEST_ASSERT_TRUE_MESSAGE(rig.unit_ptt(), what);
    }
}

// Runs until the PTT output of the radio unit is off
uint32_t ptt_off_after(Rig &rig, uint32_t limit) {
    const uint32_t at = rig.now;
    TEST_ASSERT_TRUE_MESSAGE(rig.run_until([&] { return !rig.unit_ptt(); }, limit) >= 0, "the radio still transmits");
    return rig.now - at;
}

void no_tx_reached_the_radio(Rig &rig) {
    TEST_ASSERT_EQUAL_MESSAGE(0, radio_unit_tx_commands(rig.unit), "a TX command reached the radio");
}

void key_by_cat(Rig &rig) {
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    stays_keyed(rig, 3000, "TX; does not hold");
}

// The radio stays in receive over a new call and until a new TX;
void the_request_is_gone_for_good(Rig &rig) {
    ASSERT_WITHIN_MS(rig, 90000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
    stays_in_receive(rig, 8000, "the old TX; keyed the radio again");
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    no_tx_reached_the_radio(rig);
}

void tx_keys_and_rx_releases() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    for (const char *send : {"TX;", "TX0;", "tx;", "Tx0;"}) {
        for (const size_t chunk : {1, 3, 1000}) {
            rig.cat(send, chunk);
            const uint32_t at = rig.now;
            ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
            TEST_ASSERT_LESS_OR_EQUAL(20, rig.now - at);
            TEST_ASSERT_TRUE(rig.session.ptt().cat && !rig.session.ptt().contact);
            stays_keyed(rig, 1500, "TX; does not hold");
            radio_unit_take_cat(rig.unit);
            rig.cat("RX;", chunk);
            ASSERT_WITHIN_MS(rig, 500, !rig.unit_ptt());
            stays_in_receive(rig, 500, "keyed after RX;");
            TEST_ASSERT_TRUE(contains(rig::radio_cat(rig), "RX;"));
        }
    }
    no_tx_reached_the_radio(rig);
}

void glued_commands() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    for (const size_t chunk : {1, 3, 1000}) {
        radio_unit_take_cat(rig.unit);
        rig.take_cat();
        rig.ptt_changes.clear();
        rig.cat("tx;FA;rx;", chunk);
        rig.run(1000);
        TEST_ASSERT_FALSE(rig.unit_ptt());
        TEST_ASSERT_EQUAL(2, rig.ptt_changes.size());
        TEST_ASSERT_TRUE(rig.ptt_changes[0].second.cat);
        TEST_ASSERT_FALSE(rig.ptt_changes[1].second.on());
        TEST_ASSERT_EQUAL_STRING("FA;rx;", rig::radio_cat(rig).c_str());
        TEST_ASSERT_TRUE(contains(rig.take_cat(), "FA00014074000;"));
    }
    rig.cat("TX;FA;");
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    stays_keyed(rig, 1000, "the command after TX; released");
    rig.cat("ID;RX;");
    ASSERT_WITHIN_MS(rig, 500, !rig.unit_ptt());
    rig.run(500);
    TEST_ASSERT_EQUAL_STRING("FA;ID;RX;", rig::radio_cat(rig).c_str());
    no_tx_reached_the_radio(rig);
}

void commands_that_stay_blocked() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.logs.clear();
    rig.cat("TX1;TX2;KY CQ TEST                 ;PB1;CA1;AC111;VX1;EX076000001;");
    stays_in_receive(rig, 1500, "a blocked command keyed the radio");
    TEST_ASSERT_EQUAL_STRING("", rig::radio_cat(rig).c_str());
    unsigned said = 0;
    for (const std::string &line : rig.logs) {
        said += contains(line, "command dropped");
    }
    TEST_ASSERT_EQUAL(8, said);
    TEST_ASSERT_TRUE(rig.ptt_changes.empty());
    no_tx_reached_the_radio(rig);
}

void tx_outside_a_call_is_not_remembered() {
    Rig rig;
    rig.network_up();
    rig.run(1000);
    rig.cat("TX;");
    rig.connect();
    rig.run(1);
    TEST_ASSERT_FALSE(rig.in_call());
    rig.cat("TX0;");
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    stays_in_receive(rig, 3000, "a TX; from before the call keyed the radio");
    TEST_ASSERT_TRUE(rig.ptt_changes.empty());
    rig.disconnect();
    rig.run(1000);
    rig.cat("TX;");
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    stays_in_receive(rig, 3000, "a TX; from between the calls keyed the radio");
    no_tx_reached_the_radio(rig);
}

void receive_only_is_as_it_was() {
    Rig rig({.transmit = false});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.ptt(true);
    rig.cat("TX;FA;RX;tx0;");
    stays_in_receive(rig, 3000, "keyed with transmit off");
    TEST_ASSERT_EQUAL_STRING("FA;RX;", rig::radio_cat(rig).c_str());
    TEST_ASSERT_TRUE(rig.ptt_changes.empty());
    unsigned said = 0;
    for (const std::string &line : rig.logs) {
        said += contains(line, "receive only: CAT TX command dropped");
    }
    TEST_ASSERT_EQUAL(2, said);
    no_tx_reached_the_radio(rig);
}

void link_cut_both_ways() {
    Rig rig;
    key_by_cat(rig);
    rig.to_unit.link.cut = rig.to_client.link.cut = true;
    const uint32_t at = rig.now;
    printf("CAT, link cut both ways: PTT off at the unit after %u ms\n", ptt_off_after(rig, 10000));
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kAudioLost);
    printf("  and the client releases after %u ms\n", rig.now - at);
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    rig.cat("TX;");  // Nothing heard
    stays_in_receive(rig, 1000, "keyed while nothing is heard");
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    rig.to_unit.link.cut = rig.to_client.link.cut = false;
    the_request_is_gone_for_good(rig);
}

// We do not hear the radio unit, it still hears us
void link_cut_towards_us() {
    Rig rig;
    key_by_cat(rig);
    rig.to_client.link.cut = true;
    printf("CAT, only the way to us cut: PTT off at the unit after %u ms\n", ptt_off_after(rig, 10000));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kAudioLost), static_cast<int>(rig.session.reason()));
    rig.run(2000);
    rig.to_client.link.cut = false;
    the_request_is_gone_for_good(rig);
}

// The radio unit does not hear us, we hear it: no release rule of ours can see that. The unit releases by itself
void link_cut_towards_the_unit(uint32_t cut_ms) {
    Rig rig;
    key_by_cat(rig);
    rig.to_unit.link.cut = true;
    const uint32_t at = rig.now;
    printf("CAT, only the way to the unit cut for %u s: PTT off at the unit after %u ms\n", cut_ms / 1000,
           ptt_off_after(rig, 10000));
    rig.run(cut_ms - (rig.now - at));
    const bool held = rig.session.ptt().cat;
    rig.to_unit.link.cut = false;
    const bool again = rig.run_until([&] { return rig.unit_ptt(); }, 20000) >= 0;
    printf("  the client %s the request; after the link is back the radio %s\n", held ? "still holds" : "has dropped",
           again ? "TRANSMITS AGAIN" : "stays in receive");
    TEST_ASSERT_EQUAL(held, again);
    if (again) {
        // The display still says TX, and its RX; ends it
        rig.cat("RX;");
        ASSERT_WITHIN_MS(rig, 500, !rig.unit_ptt());
        stays_in_receive(rig, 3000, "keyed after RX;");
    }
    no_tx_reached_the_radio(rig);
}

void link_cut_towards_the_unit_short() { link_cut_towards_the_unit(3000); }
void link_cut_towards_the_unit_long() { link_cut_towards_the_unit(120'000); }

void user_disconnect() {
    Rig rig;
    key_by_cat(rig);
    rig.disconnect();
    printf("CAT, disconnect: PTT off at the unit after %u ms\n", ptt_off_after(rig, 1000));
    rig.run(1000);
    rig.connect();
    the_request_is_gone_for_good(rig);
}

void disconnect_nobody_hears() {
    Rig rig;
    key_by_cat(rig);
    rig.to_unit.link.cut = true;
    rig.disconnect();
    printf("CAT, disconnect with the link cut: PTT off at the unit after %u ms\n", ptt_off_after(rig, 10000));
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    no_tx_reached_the_radio(rig);
}

void wifi_loss() {
    Rig rig;
    key_by_cat(rig);
    rig.network_down();
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    printf("CAT, WiFi lost: PTT off at the unit after %u ms\n", ptt_off_after(rig, 10000));
    rig.run(3000);
    rig.network_up();
    the_request_is_gone_for_good(rig);
}

void remote_hang_up() {
    Rig rig;
    key_by_cat(rig);
    radio_unit_hang_up(rig.unit);
    printf("CAT, the unit hangs up: PTT off at the unit after %u ms\n", ptt_off_after(rig, 1000));
    ASSERT_WITHIN_MS(rig, 1000, !rig.session.ptt().on());
    the_request_is_gone_for_good(rig);
}

void unit_restart() {
    Rig rig;
    key_by_cat(rig);
    rig.restart_unit();
    printf("CAT, unit restarts: PTT off at the unit after %u ms\n", ptt_off_after(rig, 1000));
    ASSERT_WITHIN_MS(rig, 10000, !rig.session.ptt().on());
    ASSERT_WITHIN_MS(rig, 90000, !rig.in_call() || radio_unit_call_state(rig.unit) == 2);
    stays_in_receive(rig, 5000, "the restarted unit was keyed");
    the_request_is_gone_for_good(rig);
}

void engine_stall(uint32_t ms) {
    Rig rig;
    key_by_cat(rig);
    uint32_t off_after = 0;
    for (uint32_t i = 1; i <= ms; ++i) {
        rig.stall(1);
        if (off_after == 0 && !rig.unit_ptt()) {
            off_after = i;
        }
    }
    rig.cat("TX;");  // It waited in the serial port while nothing ran
    if (off_after != 0) {
        printf("CAT, engine stall of %u ms: PTT off at the unit after %u ms\n", ms, off_after);
    } else {
        printf("CAT, engine stall of %u ms: PTT off at the unit %u ms after it\n", ms, ptt_off_after(rig, 1000));
    }
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    rig.run(300);
    stays_in_receive(rig, 3000, "keys again after the stall");
    the_request_is_gone_for_good(rig);
}

void engine_stall_short() { engine_stall(700); }
void engine_stall_long() { engine_stall(70000); }

void contact_and_cat_together() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.ptt(true);
    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    TEST_ASSERT_TRUE(rig.session.ptt().contact && rig.session.ptt().cat);
    stays_keyed(rig, 1000, "not held");
    rig.cat("RX;");
    stays_keyed(rig, 2000, "RX; released the contact");
    TEST_ASSERT_TRUE(rig.session.ptt().contact && !rig.session.ptt().cat);
    rig.cat("TX;");
    rig.ptt(false);
    stays_keyed(rig, 2000, "the contact released the request");
    rig.cat("RX;");
    ASSERT_WITHIN_MS(rig, 500, !rig.unit_ptt());
    stays_in_receive(rig, 1000, "keyed afterwards");
    no_tx_reached_the_radio(rig);
}

// PTT comes off at the limit, and the radio unit has it within a few ms
void limit_releases(Rig &rig, uint32_t since) {
    while (rig.now - since < kLimitMs - 100) {
        rig.step();
        TEST_ASSERT_TRUE_MESSAGE(rig.unit_ptt(), "released before the limit");
    }
    ASSERT_WITHIN_MS(rig, 500, !rig.unit_ptt());
    printf("limit of %u ms: PTT off at the unit after %u ms\n", kLimitMs, rig.now - since);
    TEST_ASSERT_UINT32_WITHIN(200, kLimitMs + 70, rig.now - since);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kTxLimit), static_cast<int>(rig.session.reason()));
    TEST_ASSERT_TRUE(rig::reported(rig, ClientState::kInCall, ClientReason::kTxLimit));
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    stays_in_receive(rig, 8000, "PTT came back by itself after the limit");
}

void the_limit_ends_the_contact() {
    Rig rig({.tx_limit_s = 5});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    const uint32_t since = rig.now;
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    limit_releases(rig, since);
    rig.ptt(false);
    rig.run(200);
    const uint32_t again = rig.now;
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
    limit_releases(rig, again);
    no_tx_reached_the_radio(rig);
}

void the_limit_ends_the_cat_request() {
    Rig rig({.tx_limit_s = 5});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    const uint32_t since = rig.now;
    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    limit_releases(rig, since);
    const uint32_t again = rig.now;
    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    limit_releases(rig, again);
    no_tx_reached_the_radio(rig);
}

// The time counts from when PTT came on, whoever holds it meanwhile; a TX; said again does not start it anew
void the_limit_counts_unbroken_ptt() {
    Rig rig({.tx_limit_s = 5});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    const uint32_t since = rig.now;
    rig.ptt(true);
    rig.run(2000);
    rig.cat("TX;");
    rig.run(1000);
    rig.ptt(false);
    rig.run(1000);
    rig.cat("TX;");
    rig.ptt(true);
    limit_releases(rig, since);
    // Broken in between: each time counts anew
    for (int i = 0; i < 3; ++i) {
        rig.cat("TX;");
        ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
        stays_keyed(rig, 3000, "released before the limit");
        rig.cat("RX;");
        ASSERT_WITHIN_MS(rig, 500, !rig.unit_ptt());
    }
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

// 1 ms windows of the radio's microphone input, and its PTT output, over one press of the contact
struct Press {
    int ptt_on = -1, ptt_off = -1, first_sound = -1, last_sound = -1;
    int sound_ms = 0;
};

Press press(Rig &rig, int held_ms) {
    Press seen;
    rig.ptt(true);
    for (int t = 0; t < held_ms + 1000; ++t) {
        if (t == held_ms) {
            rig.ptt(false);
        }
        rig.step();
        const bool keyed = rig.unit_ptt();
        if (keyed && seen.ptt_on < 0) {
            seen.ptt_on = t;
        }
        if (!keyed && seen.ptt_on >= 0 && seen.ptt_off < 0) {
            seen.ptt_off = t;
        }
        if (rig.unit_heard(1).rms > 1000) {
            seen.first_sound = seen.first_sound < 0 ? t : seen.first_sound;
            seen.last_sound = t;
            ++seen.sound_ms;
        }
    }
    return seen;
}

// 16 kHz, linear 16 bit, as at the radio unit at home
void the_microphone_goes_out_with_ptt_only_and_whole() {
    for (const uint32_t delay_ms : {0u, 40u}) {
        Rig rig;
        radio_unit_set_audio_quality(rig.unit, 8);
        TEST_ASSERT_TRUE(rig.connect_and_wait());
        TEST_ASSERT_EQUAL(16000, radio_unit_rate_hz(rig.unit));
        rig.to_unit.link.delay_ms = delay_ms;
        rig.microphone_hz = 1000;
        rig.run(2000);
        TEST_ASSERT_LESS_THAN(50.0, rig.unit_heard(1000).rms);
        const uint32_t silent_from = rig.session.frames_sent();
        rig.run(3000);
        TEST_ASSERT_LESS_OR_EQUAL(4, rig.session.frames_sent() - silent_from);  // Keep-alives only

        // At different moments of the packets and of the keep-alive's second
        for (int i = 0; i < 5; ++i) {
            constexpr int kHeld = 600;
            rig.run(1700 + i * 213);
            const Press seen = press(rig, kHeld);
            printf("delay %u ms: PTT at the unit %d to %d ms, sound %d to %d ms (%d ms of %d)\n", delay_ms, seen.ptt_on,
                   seen.ptt_off, seen.first_sound, seen.last_sound, seen.sound_ms, kHeld);
            TEST_ASSERT_TRUE_MESSAGE(seen.first_sound >= seen.ptt_on, "sound before the radio transmits");
            TEST_ASSERT_TRUE_MESSAGE(seen.last_sound <= seen.ptt_off, "the end is played after PTT is off");
            TEST_ASSERT_GREATER_OR_EQUAL(kHeld - 25, seen.sound_ms);
        }
        const uint32_t from = rig.session.frames_sent();
        rig.ptt(true);
        rig.run(2000);
        TEST_ASSERT_UINT32_WITHIN(3, 200, rig.session.frames_sent() - from);  // A frame each 10 ms
        const Rig::Tone tone = rig.unit_heard();
        printf("delay %u ms: at the radio %.0f Hz, rms %.0f (sent 1000 Hz, rms 5657)\n", delay_ms, tone.hz, tone.rms);
        TEST_ASSERT_DOUBLE_WITHIN(10, 1000, tone.hz);
        TEST_ASSERT_DOUBLE_WITHIN(566, 5657, tone.rms);
    }
}

// What the sound tap shows as the sent microphone: silence whenever this says so
void the_microphone_counts_as_sent_only_while_it_goes_out() {
    Rig rig;
    TEST_ASSERT_FALSE(rig.session.sends_microphone());
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.microphone_hz = 1000;
    rig.run(1000);
    TEST_ASSERT_FALSE(rig.session.sends_microphone());

    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.session.sends_microphone());
    rig.run(1000);
    TEST_ASSERT_GREATER_THAN(1000.0, rig.unit_heard().rms);
    rig.ptt(false);
    ASSERT_WITHIN_MS(rig, 500, !rig.session.sends_microphone());

    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 500, rig.session.sends_microphone());
    rig.cat("RX;");
    ASSERT_WITHIN_MS(rig, 500, !rig.session.sends_microphone());

    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.session.sends_microphone());
    rig.disconnect();
    ASSERT_WITHIN_MS(rig, 2000, !rig.session.sends_microphone());
}

// What our speaker has while PTT is on: mode 20 mutes it, and the radio unit sends sound then only if told to
void the_speaker_while_transmitting() {
    for (const bool mute : {true, false}) {
        for (const bool continuous : {false, true}) {
            Rig rig({.full_duplex = !mute});
            radio_unit_set_continuous_audio(rig.unit, continuous);
            TEST_ASSERT_TRUE(rig.connect_and_wait());
            radio_unit_set_tone(rig.unit, 1000, 8000);  // What the radio gives out: its transmit monitor
            rig.run(1500);
            TEST_ASSERT_EQUAL(0, rig::broken_pieces(rig.speaker_sound(1000), 8000));
            rig.ptt(true);
            rig.run(3000);
            const unsigned broken = rig::broken_pieces(rig.speaker_sound(1000), 8000);
            printf("%s, unit's RTP Tx mode %s: while PTT is on %u of 50 pieces broken, rms %.0f\n",
                   mute ? "mute while transmitting" : "no mute", continuous ? "Continuous" : "Normal", broken,
                   rig.speaker_tone(1000).rms);
            if (mute) {
                TEST_ASSERT_LESS_THAN(50.0, rig.speaker_tone(1000).rms);
            } else if (continuous) {
                TEST_ASSERT_EQUAL(0, broken);
            } else {
                TEST_ASSERT_GREATER_THAN(25, broken);  // Keep-alives alone
            }
            rig.ptt(false);
            rig.run(2000);
            TEST_ASSERT_EQUAL(0, rig::broken_pieces(rig.speaker_sound(1000), 8000));
        }
    }
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(tx_keys_and_rx_releases);
    RUN_TEST(glued_commands);
    RUN_TEST(commands_that_stay_blocked);
    RUN_TEST(tx_outside_a_call_is_not_remembered);
    RUN_TEST(receive_only_is_as_it_was);
    RUN_TEST(link_cut_both_ways);
    RUN_TEST(link_cut_towards_us);
    RUN_TEST(link_cut_towards_the_unit_short);
    RUN_TEST(link_cut_towards_the_unit_long);
    RUN_TEST(user_disconnect);
    RUN_TEST(disconnect_nobody_hears);
    RUN_TEST(wifi_loss);
    RUN_TEST(remote_hang_up);
    RUN_TEST(unit_restart);
    RUN_TEST(engine_stall_short);
    RUN_TEST(engine_stall_long);
    RUN_TEST(contact_and_cat_together);
    RUN_TEST(the_limit_ends_the_contact);
    RUN_TEST(the_limit_ends_the_cat_request);
    RUN_TEST(the_limit_counts_unbroken_ptt);
    RUN_TEST(the_microphone_goes_out_with_ptt_only_and_whole);
    RUN_TEST(the_microphone_counts_as_sent_only_while_it_goes_out);
    RUN_TEST(the_speaker_while_transmitting);
    return UNITY_END();
}

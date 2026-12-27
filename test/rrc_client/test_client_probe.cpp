// A call with nothing heard: after 5 s the radio unit is asked whether it still has it, and called again only if it
// says it has not
#include "client_test.h"

using rrc::ClientReason;
using rrc::ClientState;
using rrc::SocketKind;
using rig::contains;
using rig::count;
using rig::hang_ups;
using rig::probes;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint16_t kSipPort = 13000;
constexpr uint16_t kToneHz = 1000;
constexpr int kToneAmplitude = 8000;
constexpr uint32_t kHearLimitMs = 120000;

void start(Rig &rig) {
    radio_unit_set_tone(rig.unit, kToneHz, kToneAmplitude);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
}

// From now until the radio unit's tone is in our speaker again
uint32_t until_heard(Rig &rig) {
    const int ms = rig.run_until(
        [&] {
            const Rig::Tone tone = rig.speaker_tone(40);
            return rig.in_call() && tone.rms > 3000 && tone.hz > 900 && tone.hz < 1100;
        },
        kHearLimitMs);
    TEST_ASSERT_TRUE_MESSAGE(ms >= 0, "no sound again");
    return static_cast<uint32_t>(ms);
}

void set_cut(Rig &rig, bool to_unit, bool to_client) {
    rig.to_unit.link.cut = to_unit;
    rig.to_client.link.cut = to_client;
}

// Runs, and collects what the radio gets
std::string run_listening(Rig &rig, uint32_t ms) {
    std::string cat;
    for (uint32_t i = 0; i < ms; ++i) {
        rig.step();
        if (i % 500 == 499) {
            cat += radio_unit_take_cat(rig.unit);
        }
    }
    return cat + radio_unit_take_cat(rig.unit);
}

std::string text_of(const sim::Packet &packet) {
    return {packet.data.begin(), packet.data.end()};
}

bool is_sip(const sim::Packet &packet, const char *part) {
    return packet.port == kSipPort && contains(text_of(packet), part);
}

// The radio unit restarts and is neither heard nor hears for `silent_ms`. Returns once our speaker has run out of it
void restart_silent(Rig &rig, uint32_t silent_ms) {
    rig.restart_unit();
    radio_unit_set_tone(rig.unit, kToneHz, kToneAmplitude);
    set_cut(rig, true, true);
    rig.run(silent_ms);
    set_cut(rig, false, false);
    rig.run(200);
}

void unit_restart(uint32_t silent_ms, const char *host = "10.0.0.2") {
    rig::Options options;
    options.host = host;
    Rig rig(options);
    start(rig);
    std::string sip;
    uint32_t answered_ms = 0, called_ms = 0;
    rig.to_unit.drop = [&](const sim::Packet &packet) {
        if (packet.port == kSipPort) {
            sip += text_of(packet);
        }
        if (called_ms == 0 && is_sip(packet, "INVITE sip:")) {
            called_ms = rig.now;
        }
        return false;
    };
    rig.to_client.drop = [&](const sim::Packet &packet) {
        if (answered_ms == 0 && is_sip(packet, "Call-ID: probe-")) {
            answered_ms = rig.now;
        }
        return false;
    };
    const uint32_t restarted = rig.now;
    restart_silent(rig, silent_ms);
    std::string radio = radio_unit_take_cat(rig.unit);
    until_heard(rig);
    const uint32_t ms = rig.now - restarted;
    radio += run_listening(rig, 5000);

    printf("radio unit restarted, silent for %2u s%s: sound after %5u ms, %u probes, call %u ms after the answer\n",
           silent_ms / 1000, contains(host, "10.0.0.2") ? "" : ", by name", ms, probes(sip), called_ms - answered_ms);
    TEST_ASSERT_LESS_THAN(std::max<uint32_t>(silent_ms, 5000) + 2000, ms);
    TEST_ASSERT_LESS_THAN(500, called_ms - answered_ms);
    TEST_ASSERT_EQUAL(2, count(sip, "INVITE sip:"));  // Without and with the password
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(2, radio_unit_call_state(rig.unit));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

void restart_answering_at_once() { unit_restart(0); }
void restart_silent_3_s() { unit_restart(3000); }
void restart_silent_10_s() { unit_restart(10000); }
void restart_silent_20_s() { unit_restart(20000); }
void restart_by_name() { unit_restart(0, "unit.example.org"); }

// The link is away for `cut_ms` and comes back by itself: the call goes on. `towards_unit`: what we send is lost too
void cut(uint32_t cut_ms, bool towards_unit) {
    Rig rig;
    start(rig);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);

    set_cut(rig, towards_unit, true);
    std::string radio = run_listening(rig, cut_ms);
    set_cut(rig, false, false);
    const uint32_t back = until_heard(rig);
    radio += run_listening(rig, 8000);

    printf("cut %s for %2u s: sound %3u ms after the link, %2u probes seen, %u INVITEs, %u PS0\n",
           towards_unit ? "both ways " : "towards us", cut_ms / 1000, back, probes(sip), count(sip, "INVITE sip:"),
           count(radio, "PS0;"));
    TEST_ASSERT_LESS_THAN(200, back);
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_EQUAL(0, hang_ups(sip));
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
    TEST_ASSERT_TRUE(radio_unit_radio_powered(rig.unit));
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(2, radio_unit_call_state(rig.unit));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
    if (!towards_unit) {
        // One after 5 s of silence, then one a second, and none once something is heard
        TEST_ASSERT_UINT_WITHIN(1, cut_ms / 1000 - 4, probes(sip));
    }
}

void cut_8_s() { cut(8000, true); }
void cut_15_s() { cut(15000, true); }
void cut_30_s() { cut(30000, true); }
void cut_50_s() { cut(50000, true); }
void cut_57_s() { cut(57000, true); }
void cut_towards_us_15_s() { cut(15000, false); }
void cut_towards_us_30_s() { cut(30000, false); }
void cut_towards_us_57_s() { cut(57000, false); }

void stays_quiet_on_purpose(bool unit_option) {
    Rig rig;
    start(rig);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    if (unit_option) {
        radio_unit_set_audio_off(rig.unit, true);
    } else {
        rig.cat("RRM1;");
    }
    const std::string radio = run_listening(rig, 120000);
    TEST_ASSERT_LESS_THAN(100, static_cast<int>(rig.speaker_tone().rms));
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(0, probes(sip));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_EQUAL(0, count(sip, "BYE sip:"));
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
}

void muted_for_2_minutes() { stays_quiet_on_purpose(false); }
void audio_stream_off_for_2_minutes() { stays_quiet_on_purpose(true); }

// The probes of a cut towards us, as they reached a radio unit with a live call
std::vector<sim::Packet> probe_a_live_call(Rig &rig) {
    std::vector<sim::Packet> sent;
    rig.to_unit.drop = [&](const sim::Packet &packet) {
        if (is_sip(packet, "Call-ID: probe-")) {
            sent.push_back(packet);
        }
        return false;
    };
    unsigned answers = 0;
    rig.to_client.drop = [&](const sim::Packet &packet) {
        answers += is_sip(packet, "Call-ID: probe-");
        return true;  // Everything towards us is lost
    };
    rig.run(12000);
    rig.to_unit.drop = nullptr;
    rig.to_client.drop = nullptr;
    TEST_ASSERT_GREATER_THAN(5, sent.size());
    TEST_ASSERT_EQUAL_MESSAGE(0, answers, "a radio unit with a call answered a probe");
    return sent;
}

// What the radio unit does with a probe while the call is up and in use
void a_probe_changes_nothing_in_a_live_call() {
    Rig rig;
    start(rig);
    const std::vector<sim::Packet> sent = probe_a_live_call(rig);
    rig.microphone_hz = 700;
    until_heard(rig);
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    rig.run(1500);
    radio_unit_take_cat(rig.unit);

    unsigned answers = 0;
    rig.to_client.drop = [&](const sim::Packet &packet) {
        answers += is_sip(packet, "Call-ID: probe-");
        return false;
    };
    const uint8_t stranger[4] = {10, 0, 0, 77};
    std::string radio;
    for (const sim::Packet &probe : sent) {
        // From us, from another port of ours as after a NAT, and from somebody else
        rig.to_unit.send(rig.now, probe.source_port, probe.port, probe.data);
        rig.to_unit.send(rig.now, probe.source_port + 5, probe.port, probe.data);
        radio_unit_receive(rig.unit, RADIO_UNIT_SIP, stranger, 13000, probe.data.data(), probe.data.size());
        for (int i = 0; i < 100; ++i) {
            rig.step();
            TEST_ASSERT_TRUE_MESSAGE(rig.unit_ptt(), "PTT released");
        }
        radio += radio_unit_take_cat(rig.unit);
    }
    TEST_ASSERT_GREATER_THAN(3000, static_cast<int>(rig.unit_heard().rms));
    rig.ptt(false);
    rig.run(3000);
    TEST_ASSERT_EQUAL(0, answers);
    TEST_ASSERT_EQUAL(2, radio_unit_call_state(rig.unit));
    TEST_ASSERT_TRUE(radio_unit_radio_powered(rig.unit));
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
    TEST_ASSERT_EQUAL(0, rig::broken_pieces(rig.speaker_sound(1000), kToneAmplitude));
    rig.take_cat();
    rig.cat("ID;");
    rig.run(500);
    TEST_ASSERT_EQUAL_STRING("ID020;", rig::display_cat(rig).c_str());
    TEST_ASSERT_TRUE(rig.in_call());
}

// The radio unit's answer to a probe, made from the probe as it was sent
std::string answer_to(const sim::Packet &probe) {
    const std::string text = text_of(probe);
    return "SIP/2.0 200 OK" + text.substr(text.find_first_of("\r\n"));
}

std::string replaced(std::string text, const std::string &what, const std::string &with) {
    const size_t at = text.find(what);
    TEST_ASSERT_TRUE_MESSAGE(at != std::string::npos, "not in the message");
    return text.replace(at, what.size(), with);
}

void give_to_client(Rig &rig, const std::string &text, const rrc::Ipv4 &from = rig::kUnitAddress) {
    rig.session.datagram(SocketKind::kSip, from, kSipPort,
                         {reinterpret_cast<const uint8_t *>(text.data()), text.size()}, rig.now);
}

void late_and_forged_answers_do_nothing() {
    Rig rig;
    start(rig);
    std::string sip;
    // A silence that ends by itself: its probe is answered too late
    const sim::Packet first = probe_a_live_call(rig).back();
    until_heard(rig);
    rig::sniff(rig.to_unit, kSipPort, sip);
    give_to_client(rig, answer_to(first));
    rig.run(2000);
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));

    // The next silence
    std::vector<sim::Packet> sent;
    rig.to_unit.drop = [&](const sim::Packet &packet) {
        if (packet.port == kSipPort) {
            sip += text_of(packet);
            sent.push_back(packet);
        }
        return false;
    };
    rig.to_client.link.cut = true;
    rig.run(7000);
    TEST_ASSERT_GREATER_THAN(0, sent.size());
    const std::string good = answer_to(sent.back());
    give_to_client(rig, answer_to(first));                                       // Of the silence before
    give_to_client(rig, good, {10, 0, 0, 77});                                   // From somebody else
    give_to_client(rig, replaced(good, " BYE", " INVITE"));                      // Another method
    give_to_client(rig, replaced(good, "Call-ID: probe-", "Call-ID: probe-9"));  // Another Call-ID
    give_to_client(rig, replaced(good, "200 OK", "486 Busy Here"));
    give_to_client(rig, replaced(good, "200 OK", "403 Forbidden"));
    rig.run(500);
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_EQUAL(0, hang_ups(sip));

    // The same answer, as the radio unit would give it, is believed: the others were not ignored for their form
    give_to_client(rig, good);
    ASSERT_WITHIN_MS(rig, 500, count(sip, "INVITE sip:") != 0);

    // And it counts for nothing in the next call
    rig.to_client.link.cut = false;
    until_heard(rig);
    rig.to_client.link.cut = true;
    rig.run(7000);
    const unsigned invites = count(sip, "INVITE sip:");
    give_to_client(rig, good);
    give_to_client(rig, answer_to(first));
    rig.run(500);
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(invites, count(sip, "INVITE sip:"));
}

// The BYE of the call that was ended, and the probes and their answers, arrive once more when the new call is up
void late_datagrams_do_not_touch_the_new_call() {
    Rig rig;
    start(rig);
    std::vector<sim::Packet> byes, answers;
    rig.to_unit.drop = [&](const sim::Packet &packet) {
        if (is_sip(packet, "BYE sip:")) {
            byes.push_back(packet);
        }
        return false;
    };
    rig.to_client.drop = [&](const sim::Packet &packet) {
        if (packet.port == kSipPort && contains(text_of(packet), " BYE")) {
            answers.push_back(packet);
        }
        return false;
    };
    restart_silent(rig, 0);
    until_heard(rig);
    rig.run(3000);
    rig.to_unit.drop = nullptr;
    rig.to_client.drop = nullptr;
    radio_unit_take_cat(rig.unit);

    std::string both;
    for (const sim::Packet &packet : byes) {
        both += text_of(packet);
        rig.to_unit.send(rig.now, packet.source_port, packet.port, packet.data);
    }
    TEST_ASSERT_GREATER_THAN(0, hang_ups(both));
    TEST_ASSERT_GREATER_THAN(0, probes(both));
    std::string radio = run_listening(rig, 3000);
    for (const sim::Packet &packet : answers) {
        rig.to_client.send(rig.now, packet.source_port, packet.port, packet.data);
    }
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    radio += run_listening(rig, 3000);
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(2, radio_unit_call_state(rig.unit));
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_LESS_THAN(200, until_heard(rig));
}

// PTT or the key stays closed while the radio unit restarts and is called again
void a_contact_held_over_a_restart(bool straight_key) {
    Rig rig;
    start(rig);
    const auto close = [&](bool closed) {
        if (straight_key) {
            rig.contacts.straight = closed;
        } else {
            rig.ptt(closed);
        }
    };
    const auto keyed = [&] { return straight_key ? rig.unit_key() : rig.unit_ptt(); };
    close(true);
    ASSERT_WITHIN_MS(rig, 500, keyed());
    restart_silent(rig, 0);
    for (uint32_t i = 0; i < 20000; ++i) {
        rig.step();
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt() || rig.unit_key(), "the held contact keyed the radio");
    }
    TEST_ASSERT_TRUE(rig.in_call());
    close(false);
    rig.run(500);
    close(true);
    ASSERT_WITHIN_MS(rig, 1000, keyed());
}

void ptt_held_over_a_restart() { a_contact_held_over_a_restart(false); }
void key_held_over_a_restart() { a_contact_held_over_a_restart(true); }

void the_new_call_is_muted_again() {
    Rig rig;
    start(rig);
    rig.cat("RRM1;");
    rig.run(3000);
    restart_silent(rig, 0);
    ASSERT_WITHIN_MS(rig, 8000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
    rig.run(4000);
    TEST_ASSERT_LESS_THAN(100, static_cast<int>(rig.speaker_tone().rms));
    TEST_ASSERT_TRUE(rig.in_call());
}

// Disconnect 7 s into a silence, while it is being probed
void disconnect_in_a_silence(const char *what, bool to_unit, bool restart) {
    Rig rig;
    start(rig);
    if (restart) {
        restart_silent(rig, 0);
        set_cut(rig, true, true);  // Still silent
    } else {
        set_cut(rig, to_unit, true);
    }
    rig.run(7000);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    rig.disconnect();
    const int off = rig.run_until([&] { return !radio_unit_radio_powered(rig.unit); }, 75000);
    if (!restart) {
        printf("disconnect 7 s into a cut %s: radio off after %d ms\n", what, off);
        TEST_ASSERT_TRUE_MESSAGE(off >= 0, "the radio stays on");
    }
    set_cut(rig, false, false);
    rig.run(20000);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kIdle), static_cast<int>(rig.session.state()));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_EQUAL(0, probes(sip));
}

void disconnect_in_a_cut_of_both_ways() { disconnect_in_a_silence("both ways", true, false); }
void disconnect_in_a_cut_towards_us() { disconnect_in_a_silence("towards us", false, false); }
void disconnect_with_the_unit_away() { disconnect_in_a_silence("", true, true); }

// The user is quicker than the new call: the answer has ended the old one, nothing has been called yet
void disconnect_right_after_the_answer() {
    Rig rig;
    start(rig);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    restart_silent(rig, 0);
    ASSERT_WITHIN_MS(rig, 8000, !rig.in_call());
    rig.disconnect();
    rig.run(20000);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kIdle), static_cast<int>(rig.session.state()));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
}

void network_lost_during_the_silence() {
    for (const uint32_t after_ms : {4500U, 6000U, 13000U}) {
        Rig rig;
        start(rig);
        set_cut(rig, true, true);
        rig.run(after_ms);
        rig.network_down();
        std::string sip;
        rig::sniff(rig.to_unit, kSipPort, sip);
        rig.run(10000);
        TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNetworkDown), static_cast<int>(rig.session.reason()));
        TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
        TEST_ASSERT_EQUAL(0, probes(sip));
        set_cut(rig, false, false);
        rig.network_up();
        const uint32_t back = until_heard(rig);
        printf("network down %4.1f s into a cut: sound %u ms after it is back\n", after_ms / 1000.0, back);
        TEST_ASSERT_LESS_THAN(1000, back);
    }
}

// The radio unit comes back with another password: the new call is refused once and that is the end
void a_wrong_password_at_the_new_call() {
    Rig rig;
    start(rig);
    rig.replace_unit("otherpw");
    const int ms = rig.run_until([&] { return rig.session.reason() == ClientReason::kWrongPassword; }, 75000);
    printf("another password after a restart: refused after %d ms\n", ms);
    TEST_ASSERT_TRUE(ms >= 0 && ms < 8000);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    rig.run(60000);
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_EQUAL(0, probes(sip));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kWrongPassword), static_cast<int>(rig.session.reason()));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(restart_answering_at_once);
    RUN_TEST(restart_silent_3_s);
    RUN_TEST(restart_silent_10_s);
    RUN_TEST(restart_silent_20_s);
    RUN_TEST(restart_by_name);
    RUN_TEST(cut_8_s);
    RUN_TEST(cut_15_s);
    RUN_TEST(cut_30_s);
    RUN_TEST(cut_50_s);
    RUN_TEST(cut_57_s);
    RUN_TEST(cut_towards_us_15_s);
    RUN_TEST(cut_towards_us_30_s);
    RUN_TEST(cut_towards_us_57_s);
    RUN_TEST(muted_for_2_minutes);
    RUN_TEST(audio_stream_off_for_2_minutes);
    RUN_TEST(a_probe_changes_nothing_in_a_live_call);
    RUN_TEST(late_and_forged_answers_do_nothing);
    RUN_TEST(late_datagrams_do_not_touch_the_new_call);
    RUN_TEST(ptt_held_over_a_restart);
    RUN_TEST(key_held_over_a_restart);
    RUN_TEST(the_new_call_is_muted_again);
    RUN_TEST(disconnect_in_a_cut_of_both_ways);
    RUN_TEST(disconnect_in_a_cut_towards_us);
    RUN_TEST(disconnect_with_the_unit_away);
    RUN_TEST(disconnect_right_after_the_answer);
    RUN_TEST(network_lost_during_the_silence);
    RUN_TEST(a_wrong_password_at_the_new_call);
    return UNITY_END();
}

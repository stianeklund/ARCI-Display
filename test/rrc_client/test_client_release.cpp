// The release rule: whatever ends a transmission, PTT and key come up, and stay up until the contact was opened
#include "client_test.h"

using rrc::ClientReason;
using rrc::ClientState;
using rig::contains;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint16_t kSipPort = 13000;

void transmit(Rig &rig) {
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    rig.run(3000);
}

uint32_t radio_releases(Rig &rig, uint32_t limit) {
    const uint32_t at = rig.now;
    TEST_ASSERT_TRUE_MESSAGE(rig.run_until([&] { return !rig.unit_ptt() && !rig.unit_key(); }, limit) >= 0,
                             "the radio still transmits");
    return rig.now - at;
}

// The radio stays in receive as long as the contact is not opened, also in a call that comes after
void held_contact_stays_dead(Rig &rig) {
    ASSERT_WITHIN_MS(rig, 90000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
    for (int i = 0; i < 8000; ++i) {
        rig.step();
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt(), "the held contact keyed the radio");
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_key(), "the held key keyed the radio");
    }
    rig.ptt(false);
    rig.contacts.straight = false;
    rig.run(500);
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
}

void user_disconnect() {
    Rig rig;
    transmit(rig);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    rig.disconnect();
    const size_t off = sip.find("8VOff");
    const size_t bye = sip.find("BYE ");
    TEST_ASSERT_TRUE(off != std::string::npos && bye != std::string::npos);
    TEST_ASSERT_LESS_THAN(bye, off);  // Released while the link still works
    printf("user disconnect: radio releases after %u ms\n", radio_releases(rig, 1000));
    rig.to_unit.drop = nullptr;
    rig.run(1000);
    rig.connect();
    held_contact_stays_dead(rig);
}

void user_disconnect_with_the_bye_lost() {
    Rig rig;
    transmit(rig);
    rig.to_unit.drop = [](const sim::Packet &packet) {
        return packet.data.size() > 4 && std::string(packet.data.begin(), packet.data.begin() + 4) == "BYE ";
    };
    rig.disconnect();
    printf("BYE lost: radio releases after %u ms\n", radio_releases(rig, 1000));
}

void everything_of_the_disconnect_lost() {
    Rig rig;
    transmit(rig);
    rig.to_unit.link.cut = true;
    rig.disconnect();
    const uint32_t took = radio_releases(rig, 10000);
    printf("disconnect not heard by the radio unit: it releases after %u ms\n", took);
}

void remote_hang_up() {
    Rig rig;
    transmit(rig);
    radio_unit_hang_up(rig.unit);
    printf("remote hang-up: radio releases after %u ms\n", radio_releases(rig, 1000));
    ASSERT_WITHIN_MS(rig, 1000, !rig.in_call());
    held_contact_stays_dead(rig);
}

void network_cut() {
    Rig rig;
    transmit(rig);
    rig.to_unit.link.cut = rig.to_client.link.cut = true;
    const uint32_t at = rig.now;
    printf("network cut with PTT: the radio transmits for another %u ms\n", radio_releases(rig, 10000));
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kAudioLost);
    printf("network cut: we release and report after %u ms\n", rig.now - at);
    rig.run(3000);
    rig.to_unit.link.cut = rig.to_client.link.cut = false;
    held_contact_stays_dead(rig);
}

// The radio unit does not hear us any more, we still hear it
void one_way_cut() {
    Rig rig;
    transmit(rig);
    rig.to_unit.link.cut = true;
    printf("only our direction cut: the radio transmits for another %u ms\n", radio_releases(rig, 10000));
}

void network_cut_with_the_key_down() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.contacts.straight = true;
    ASSERT_WITHIN_MS(rig, 300, rig.unit_key());
    rig.run(200);
    rig.to_unit.link.cut = rig.to_client.link.cut = true;
    const uint32_t at = rig.now;
    ASSERT_WITHIN_MS(rig, 2000, !rig.unit_key());
    printf("network cut with the key down: key up at the radio after %u ms\n", rig.now - at);
    printf("network cut with the key down: PTT off at the radio after %u ms\n",
           radio_releases(rig, 10000) + (rig.now - at));
}

void network_down() {
    Rig rig;
    transmit(rig);
    rig.network_down();
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNetworkDown), static_cast<int>(rig.session.reason()));
    printf("our network down: radio releases after %u ms\n", radio_releases(rig, 10000));
    rig.run(3000);
    rig.network_up();
    held_contact_stays_dead(rig);
}

void engine_stall(uint32_t ms) {
    Rig rig;
    transmit(rig);
    rig.contacts.straight = true;
    ASSERT_WITHIN_MS(rig, 300, rig.unit_key());
    uint32_t released_after = 0;
    const uint32_t at = rig.now;
    // What the radio does while our engine stands still
    for (uint32_t i = 0; i < ms; ++i) {
        rig.stall(1);
        if (released_after == 0 && !rig.unit_ptt() && !rig.unit_key()) {
            released_after = rig.now - at;
        }
    }
    const size_t events = rig.key_events.size();
    const uint32_t resumed = rig.now;
    const uint32_t took = released_after != 0 ? 0 : radio_releases(rig, 1000);
    if (released_after != 0) {
        printf("engine stall of %u ms: the radio unit released by itself after %u ms\n", ms, released_after);
    } else {
        printf("engine stall of %u ms: released %u ms after the engine came back\n", ms, took);
    }
    rig.run(100);  // The engine is back
    TEST_ASSERT_TRUE(rig::reported(rig, ClientState::kInCall, ClientReason::kStalled) ||
                     rig::reported(rig, ClientState::kError, ClientReason::kStalled));
    while (rig.now - resumed < 3000) {
        rig.step();
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt() && rig.now - resumed > 300, "keys again after the stall");
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_key(), "a stale key event keyed the radio");
    }
    printf("  key events after the stall: %zu\n", rig.key_events.size() - events);
    held_contact_stays_dead(rig);
}

// The radio unit still hears us, we do not hear it
void lose_the_unit(Rig &rig) {
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.to_client.link.cut = true;
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kAudioLost);
    rig.run(500);
}

void stays_in_receive(Rig &rig, uint32_t ms, const char *what) {
    while (ms-- != 0) {
        rig.step();
        TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt() || rig.unit_key(), what);
    }
}

// The audio comes back with the contacts as they are
void hear_again(Rig &rig) {
    rig.to_client.link.cut = false;
    stays_in_receive(rig, 3000, "a contact held over the loss keyed the radio");
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

void no_new_ptt_while_nothing_is_heard() {
    Rig rig;
    lose_the_unit(rig);
    rig.ptt(true);
    stays_in_receive(rig, 3000, "PTT pressed while nothing is heard");
    hear_again(rig);
    rig.ptt(false);
    rig.run(200);
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
}

void no_key_down_while_nothing_is_heard() {
    Rig rig;
    lose_the_unit(rig);
    rig.contacts.straight = true;
    stays_in_receive(rig, 3000, "key pressed while nothing is heard");
    hear_again(rig);
    rig.contacts.straight = false;
    rig.run(500);
    rig.contacts.straight = true;
    ASSERT_WITHIN_MS(rig, 500, rig.unit_key());
}

void a_stall_does_not_end_the_loss() {
    Rig rig;
    lose_the_unit(rig);
    rig.stall(1000);
    rig.run(200);
    rig.ptt(true);
    rig.contacts.straight = true;
    stays_in_receive(rig, 3000, "keyed after a stall while nothing is heard");
    hear_again(rig);
}

void the_stall_is_forgotten_when_audio_arrives() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.stall(700);
    rig.run(2000);
    TEST_ASSERT_TRUE(rig::reported(rig, ClientState::kInCall, ClientReason::kStalled));
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

void a_stall_outside_a_call_is_no_error() {
    Rig rig;
    rig.network_up();
    rig.run(1000);
    rig.stall(700);
    rig.run(200);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kIdle), static_cast<int>(rig.session.state()));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));

    rig.to_unit.link.cut = true;
    rig.connect();
    ASSERT_WITHIN_MS(rig, 5000, rig.session.state() == ClientState::kCalling);
    rig.stall(700);
    rig.run(200);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kCalling), static_cast<int>(rig.session.state()));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

void engine_stall_short() { engine_stall(700); }
void engine_stall_long() { engine_stall(10000); }
void engine_stall_very_long() { engine_stall(70000); }

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(user_disconnect);
    RUN_TEST(user_disconnect_with_the_bye_lost);
    RUN_TEST(everything_of_the_disconnect_lost);
    RUN_TEST(remote_hang_up);
    RUN_TEST(network_cut);
    RUN_TEST(one_way_cut);
    RUN_TEST(network_cut_with_the_key_down);
    RUN_TEST(network_down);
    RUN_TEST(engine_stall_short);
    RUN_TEST(engine_stall_long);
    RUN_TEST(engine_stall_very_long);
    RUN_TEST(no_new_ptt_while_nothing_is_heard);
    RUN_TEST(no_key_down_while_nothing_is_heard);
    RUN_TEST(a_stall_does_not_end_the_loss);
    RUN_TEST(the_stall_is_forgotten_when_audio_arrives);
    RUN_TEST(a_stall_outside_a_call_is_no_error);
    return UNITY_END();
}

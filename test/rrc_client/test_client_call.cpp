// Connecting, the reasons a call does not come about, and calls one after another
#include "client_test.h"

using rrc::ClientReason;
using rrc::ClientState;
using rig::contains;
using rig::count;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr uint16_t kSipPort = 13000;

void connects_with_the_password_and_passes_cat() {
    Rig rig;
    std::string from_client, from_unit;
    rig::sniff(rig.to_unit, kSipPort, from_client);
    rig::sniff(rig.to_client, kSipPort, from_unit);
    rig.network_up();
    rig.run(1000);
    TEST_ASSERT_EQUAL(0, rig.to_unit.sent_to[kSipPort]);

    const uint32_t started = rig.now;
    rig.connect();
    ASSERT_WITHIN_MS(rig, 10000, rig.in_call());
    printf("connect: in call after %u ms\n", rig.now - started);
    TEST_ASSERT_TRUE(contains(from_unit, "401"));  // The challenge
    TEST_ASSERT_TRUE(contains(from_client, "Authorization: Digest"));
    TEST_ASSERT_FALSE(contains(from_client, rig::kPassword));
    ASSERT_WITHIN_MS(rig, 5000, radio_unit_radio_powered(rig.unit));
    printf("connect: radio powered after %u ms\n", rig.now - started);
    for (const std::string &line : rig.logs) {
        TEST_ASSERT_FALSE(contains(line, rig::kPassword));
    }

    rig.run(3000);
    rig.take_cat();
    radio_unit_take_cat(rig.unit);

    // Nothing of the control unit's own poll reaches the display. What the radio itself says does, unchanged
    rig.run(5000);
    const std::string idle = rig.take_cat();
    TEST_ASSERT_FALSE(contains(idle, "PS;"));
    TEST_ASSERT_EQUAL_STRING("", rig::without(idle, "PS1;").c_str());
    printf("idle in call: %u PS1; replies of the radio in 5 s\n", count(idle, "PS1;"));

    for (const size_t chunk : {1, 2, 3, 5, 100}) {
        rig.cat("ID;FA;ID;", chunk);
        rig.run(300);
        TEST_ASSERT_EQUAL_STRING("ID020;FA00014074000;ID020;", rig::display_cat(rig).c_str());
        TEST_ASSERT_EQUAL_STRING("ID;FA;ID;", rig::radio_cat(rig).c_str());
    }
    // Cut inside a command, with time between the pieces
    rig.cat("F");
    rig.run(150);
    rig.cat("A;I");
    rig.run(150);
    rig.cat("D;");
    rig.run(300);
    TEST_ASSERT_EQUAL_STRING("FA00014074000;ID020;", rig::display_cat(rig).c_str());

    // The display's own PS; is the radio's business
    radio_unit_take_cat(rig.unit);
    rig.cat("PS;");
    rig.run(300);
    TEST_ASSERT_TRUE(contains(rig.take_cat(), "PS1;"));

    // What the radio says by itself
    radio_unit_cat_from_radio(rig.unit, "FA00007074000;");
    rig.run(300);
    TEST_ASSERT_EQUAL_STRING("FA00007074000;", rig::display_cat(rig).c_str());
}

void many_commands_at_once() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    std::string commands, replies;
    for (int i = 0; i < 60; ++i) {
        commands += "FA;ID;";
        replies += "FA00014074000;ID020;";
    }
    rig.cat(commands);
    rig.run(3000);
    TEST_ASSERT_EQUAL_STRING(commands.c_str(), rig::radio_cat(rig).c_str());
    TEST_ASSERT_EQUAL_STRING(replies.c_str(), rig::display_cat(rig).c_str());
}

void the_display_switches_the_radio_off() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.cat("PS0;");
    ASSERT_WITHIN_MS(rig, 3000, rig.session.state() == ClientState::kIdle);
    ASSERT_WITHIN_MS(rig, 1000, !radio_unit_radio_powered(rig.unit));
    rig.run(20000);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kIdle), static_cast<int>(rig.session.state()));
    TEST_ASSERT_TRUE(rig.connect_and_wait());
}

void disconnect_switches_the_radio_off_and_ends_the_call() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.disconnect();
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kIdle), static_cast<int>(rig.session.state()));
    ASSERT_WITHIN_MS(rig, 1000, !radio_unit_radio_powered(rig.unit) && radio_unit_call_state(rig.unit) == 0);
    TEST_ASSERT_TRUE(contains(radio_unit_take_cat(rig.unit), "PS0;"));
    const size_t sent = rig.to_unit.sent;
    rig.run(30000);
    TEST_ASSERT_EQUAL(sent, rig.to_unit.sent);
}

void a_wrong_password_ends_the_calling_until_the_user_connects_again() {
    Rig rig({.password = "wrong"});
    std::string from_client;
    rig::sniff(rig.to_unit, kSipPort, from_client);
    rig.network_up();
    rig.run(1000);
    rig.connect();
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kWrongPassword);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kError), static_cast<int>(rig.session.state()));
    TEST_ASSERT_FALSE(radio_unit_radio_powered(rig.unit));

    rig.run(1000);
    const size_t sent = rig.to_unit.sent;
    from_client.clear();
    const auto stays_refused = [&rig](uint32_t ms) {
        rig.run(ms);
        TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kError), static_cast<int>(rig.session.state()));
        TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kWrongPassword), static_cast<int>(rig.session.reason()));
    };
    stays_refused(60000);
    TEST_ASSERT_EQUAL(sent, rig.to_unit.sent);
    // Nor does a network that goes and comes, or the display's power on
    rig.network_down();
    stays_refused(2000);
    rig.network_up();
    stays_refused(20000);
    rig.cat("PS1;");
    stays_refused(20000);
    TEST_ASSERT_EQUAL(0, count(from_client, "INVITE sip:"));

    // The user's connect tries once more: the INVITE and the one that answers the challenge
    rig.connect();
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kWrongPassword);
    stays_refused(30000);
    TEST_ASSERT_EQUAL(2, count(from_client, "INVITE sip:"));

    rig.disconnect();
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kIdle), static_cast<int>(rig.session.state()));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
    rig.run(10000);
    rig.connect();
    ASSERT_WITHIN_MS(rig, 15000, rig.session.reason() == ClientReason::kWrongPassword);
    TEST_ASSERT_EQUAL(4, count(from_client, "INVITE sip:"));
}

// A challenge that the network delivers twice looks like a refusal to OpenRRC's session
void a_challenge_that_arrives_twice_is_no_wrong_password() {
    Rig rig;
    bool challenged = false;
    rig.to_client.drop = [&rig, &challenged](const sim::Packet &packet) {
        const std::string_view text{reinterpret_cast<const char *>(packet.data.data()), packet.data.size()};
        const bool first = !challenged && packet.port == kSipPort && text.starts_with("SIP/2.0 401");
        rig.to_client.link.duplicate_permille = first ? 1000 : 0;
        challenged = challenged || first;
        return false;
    };
    rig.network_up();
    rig.run(1000);
    rig.connect();
    ASSERT_WITHIN_MS(rig, 30000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
    TEST_ASSERT_TRUE(challenged);
    for (const rig::Status &status : rig.statuses) {
        TEST_ASSERT_NOT_EQUAL(static_cast<int>(ClientReason::kWrongPassword), static_cast<int>(status.reason));
    }
}

void no_answer_is_reported_and_the_next_try_works() {
    Rig rig;
    std::string from_client;
    rig::sniff(rig.to_unit, kSipPort, from_client);
    rig.to_unit.link.cut = true;
    rig.network_up();
    rig.run(1000);
    const uint32_t started = rig.now;
    rig.connect();
    ASSERT_WITHIN_MS(rig, 20000, rig.session.reason() == ClientReason::kNoAnswer);
    printf("no answer: reported after %u ms\n", rig.now - started);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kError), static_cast<int>(rig.session.state()));
    from_client.clear();
    rig.run(60000);
    TEST_ASSERT_LESS_OR_EQUAL(12, count(from_client, "INVITE sip:"));

    rig.to_unit.link.cut = false;
    const uint32_t healed = rig.now;
    ASSERT_WITHIN_MS(rig, 20000, rig.in_call());
    printf("no answer: in call %u ms after the link came back\n", rig.now - healed);
}

void a_name_that_does_not_resolve_is_reported_and_tried_again() {
    Rig rig({.host = "shack.example"});
    rig.resolver_fails = true;
    rig.network_up();
    rig.run(1000);
    rig.connect();
    ASSERT_WITHIN_MS(rig, 1000, rig.session.reason() == ClientReason::kNameNotResolved);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kError), static_cast<int>(rig.session.state()));
    rig.run(60000);
    printf("name not resolved: %u lookups in 60 s\n", rig.resolves);
    TEST_ASSERT_LESS_OR_EQUAL(12, rig.resolves);
    TEST_ASSERT_GREATER_OR_EQUAL(5, rig.resolves);
    TEST_ASSERT_EQUAL(0, rig.to_unit.sent);

    rig.resolver_fails = false;
    ASSERT_WITHIN_MS(rig, 15000, rig.in_call());
}

void a_resolver_that_never_answers_is_asked_again() {
    Rig rig({.host = "shack.example"});
    rig.resolver_answers = false;
    rig.network_up();
    rig.connect();
    rig.run(40000);
    TEST_ASSERT_EQUAL(3, rig.resolves);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientState::kResolving), static_cast<int>(rig.session.state()));
    rig.resolver_answers = true;
    ASSERT_WITHIN_MS(rig, 25000, rig.in_call());
}

void calls_one_after_another() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    for (int i = 0; i < 10; ++i) {
        if (i % 2 == 0) {
            rig.disconnect();
            rig.run(2000);
            rig.connect();
        } else {
            radio_unit_hang_up(rig.unit);
            ASSERT_WITHIN_MS(rig, 2000, !rig.in_call());
            TEST_ASSERT_TRUE(rig::reported(rig, ClientState::kError, ClientReason::kRemoteHangup));
        }
        const uint32_t started = rig.now;
        ASSERT_WITHIN_MS(rig, 15000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
        const uint32_t took = rig.now - started;
        ASSERT_WITHIN_MS(rig, 8000, radio_unit_radio_powered(rig.unit));
        rig.run(1500);
        rig.take_cat();
        rig.cat("ID;");
        rig.run(300);
        TEST_ASSERT_EQUAL_STRING("ID020;", rig::display_cat(rig).c_str());
        printf("call %d (after our %s): %u ms\n", i + 2, i % 2 == 0 ? "disconnect" : "peer's hang-up", took);
    }
}

void the_radio_unit_restarts_in_a_call() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.restart_unit();
    const uint32_t started = rig.now;
    ASSERT_WITHIN_MS(rig, 6000, rig.session.reason() == ClientReason::kAudioLost);
    printf("unit restart: audio lost reported after %u ms\n", rig.now - started);
    ASSERT_WITHIN_MS(rig, 90000, !rig.in_call());
    printf("unit restart: call dropped after %u ms\n", rig.now - started);
    ASSERT_WITHIN_MS(rig, 90000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
    printf("unit restart: in call again after %u ms\n", rig.now - started);
    rig.run(3000);
    rig.take_cat();
    rig.cat("ID;");
    rig.run(500);
    TEST_ASSERT_EQUAL_STRING("ID020;", rig::display_cat(rig).c_str());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(connects_with_the_password_and_passes_cat);
    RUN_TEST(many_commands_at_once);
    RUN_TEST(the_display_switches_the_radio_off);
    RUN_TEST(disconnect_switches_the_radio_off_and_ends_the_call);
    RUN_TEST(a_wrong_password_ends_the_calling_until_the_user_connects_again);
    RUN_TEST(a_challenge_that_arrives_twice_is_no_wrong_password);
    RUN_TEST(no_answer_is_reported_and_the_next_try_works);
    RUN_TEST(a_name_that_does_not_resolve_is_reported_and_tried_again);
    RUN_TEST(a_resolver_that_never_answers_is_asked_again);
    RUN_TEST(calls_one_after_another);
    RUN_TEST(the_radio_unit_restarts_in_a_call);
    return UNITY_END();
}

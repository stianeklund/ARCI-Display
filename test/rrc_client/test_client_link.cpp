// What the loss of the link does, and what it does not do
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
constexpr uint16_t kRtpPort = 13001;

struct Cut {
    bool to_unit;
    uint32_t ms;
};

// Far longer than the 5 s after which PTT and key are released, and shorter than OpenRRC's own 60 s: the call is
// kept. A new call would switch the radio off, see a_second_call_without_a_bye_switches_the_radio_off
void a_cut_leaves_the_call_and_the_radio_alone(const Cut &cut) {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 500, rig.unit_ptt());
    rig.run(1000);
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    radio_unit_take_cat(rig.unit);
    std::string radio;

    rig.to_unit.link.cut = cut.to_unit;
    rig.to_client.link.cut = true;
    for (uint32_t i = 0; i < cut.ms + 10000; ++i) {
        if (i == cut.ms) {
            rig.to_unit.link.cut = rig.to_client.link.cut = false;
        }
        rig.step();
        if (i > 6000) {
            TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt(), "the held contact keyed the radio");
        }
        if (i % 500 == 0) {
            radio += radio_unit_take_cat(rig.unit);
        }
        TEST_ASSERT_TRUE_MESSAGE(rig.in_call(), "the call ended");
    }
    radio += radio_unit_take_cat(rig.unit);
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
    TEST_ASSERT_TRUE(radio_unit_radio_powered(rig.unit));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_EQUAL(0, count(sip, "BYE sip:"));
    TEST_ASSERT_EQUAL(2, radio_unit_call_state(rig.unit));
    TEST_ASSERT_TRUE(rig::reported(rig, ClientState::kInCall, ClientReason::kAudioLost));
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
}

void a_cut_of_both_ways_for_20_s() { a_cut_leaves_the_call_and_the_radio_alone({true, 20000}); }
void a_cut_of_both_ways_for_40_s() { a_cut_leaves_the_call_and_the_radio_alone({true, 40000}); }
void a_cut_towards_us_for_20_s() { a_cut_leaves_the_call_and_the_radio_alone({false, 20000}); }
void a_cut_towards_us_for_40_s() { a_cut_leaves_the_call_and_the_radio_alone({false, 40000}); }

void the_sound_alone_is_lost_and_cat_goes_on() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    rig.to_client.drop = [](const sim::Packet &packet) { return packet.port == kRtpPort; };
    rig.run(30000);
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kAudioLost), static_cast<int>(rig.session.reason()));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    rig.ptt(true);
    rig.run(2000);
    TEST_ASSERT_FALSE(rig.unit_ptt());
    rig.take_cat();
    rig.cat("ID;");
    rig.run(500);
    TEST_ASSERT_EQUAL_STRING("ID020;", rig::display_cat(rig).c_str());
    TEST_ASSERT_FALSE(contains(radio_unit_take_cat(rig.unit), "PS0;"));
}

// Why a call with nothing heard is not dialled again. The radio unit replaces the old call of the same caller, and
// while it does so it sees no call and switches the radio off. A redial would do that whenever the unit still hears
// us. When this test fails, OpenRRC has changed and a redial can be considered
void a_second_call_without_a_bye_switches_the_radio_off() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_take_cat(rig.unit);
    rig.restart_client();
    rig.network_up();
    rig.connect();
    std::string radio;
    for (int i = 0; i < 100; ++i) {
        rig.run(100);
        radio += radio_unit_take_cat(rig.unit);
    }
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_TRUE(contains(radio, "PS0;"));
    TEST_ASSERT_TRUE(radio_unit_radio_powered(rig.unit));  // Switched on again
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(a_cut_of_both_ways_for_20_s);
    RUN_TEST(a_cut_of_both_ways_for_40_s);
    RUN_TEST(a_cut_towards_us_for_20_s);
    RUN_TEST(a_cut_towards_us_for_40_s);
    RUN_TEST(the_sound_alone_is_lost_and_cat_goes_on);
    RUN_TEST(a_second_call_without_a_bye_switches_the_radio_off);
    return UNITY_END();
}

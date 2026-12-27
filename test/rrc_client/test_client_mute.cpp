// The audio stream switched off on purpose, by ARCI with RRM1; or by the radio unit's own option. The unit then only
// sends a frame of silence about once a second: that is a working link, not a lost one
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
constexpr uint32_t kThreeMinutes = 180000;

void lose_5_percent(Rig &rig) {
    rig.to_unit.link.loss_permille = rig.to_client.link.loss_permille = 50;
}

// The CAT link has no retransmission: asked again until answered
bool answered(Rig &rig, const char *command, const char *reply) {
    for (int i = 0; i < 10; ++i) {
        rig.take_cat();
        rig.cat(command);
        rig.run(500);
        if (contains(rig.take_cat(), reply)) {
            return true;
        }
    }
    return false;
}

bool silent(const Rig &rig) {
    return rig.speaker_tone().rms < 100;
}

bool heard(const Rig &rig) {
    return rig.speaker_tone().rms > 1000;
}

// Muted for three minutes: the call stays, nothing counts as lost, PTT and CAT work
void stays_muted(Rig &rig, bool lossy) {
    std::string sip;
    rig::sniff(rig.to_unit, kSipPort, sip);
    rig.run(3000);  // The last sound leaves the jitter buffer
    (void)rig.session.take_receive_stats();
    const uint32_t lost = rig.session.take_receive_stats().lost;
    radio_unit_take_cat(rig.unit);
    rig.statuses.clear();
    std::string radio;
    for (uint32_t i = 0; i < kThreeMinutes; ++i) {
        rig.step();
        if (i % 500 == 0) {
            radio += radio_unit_take_cat(rig.unit);
            TEST_ASSERT_TRUE_MESSAGE(rig.in_call(), "the call ended");
        }
    }
    TEST_ASSERT_TRUE(silent(rig));
    TEST_ASSERT_FALSE(rig::reported(rig, ClientState::kInCall, ClientReason::kAudioLost));
    TEST_ASSERT_EQUAL(0, count(sip, "INVITE sip:"));
    TEST_ASSERT_FALSE(contains(radio, "PS0;"));
    const rrc::ReceiveStats stats = rig.session.take_receive_stats();
    TEST_ASSERT_TRUE(stats.keep_alive_only);
    if (!lossy) {
        TEST_ASSERT_EQUAL(lost, stats.lost);
        TEST_ASSERT_LESS_THAN(200, stats.longest_gap_ms);
    }
    TEST_ASSERT_TRUE(answered(rig, "ID;", "ID020;"));
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 1000, rig.unit_ptt());
    rig.run(3000);
    TEST_ASSERT_TRUE(rig.unit_ptt());
    rig.ptt(false);
    ASSERT_WITHIN_MS(rig, 1000, !rig.unit_ptt());
    TEST_ASSERT_FALSE(rig::reported(rig, ClientState::kInCall, ClientReason::kAudioLost));
    rig.to_unit.drop = nullptr;
}

void muted_by_the_display(bool lossy) {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, 8000);
    rig.run(2000);
    TEST_ASSERT_TRUE(heard(rig));
    if (lossy) {
        lose_5_percent(rig);
    }
    TEST_ASSERT_TRUE(answered(rig, "RRM1;", "RRM11;"));
    stays_muted(rig, lossy);
    TEST_ASSERT_TRUE(answered(rig, "RRM;", "RRM11;"));
    TEST_ASSERT_TRUE(answered(rig, "RRM0;", "RRM00;"));
    rig.run(2000);
    TEST_ASSERT_TRUE(heard(rig));
    TEST_ASSERT_FALSE(rig.session.take_receive_stats().keep_alive_only);
}

void audio_off_at_the_radio_unit(bool lossy) {
    Rig rig;
    radio_unit_set_audio_off(rig.unit, true);
    radio_unit_set_tone(rig.unit, 700, 8000);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    if (lossy) {
        lose_5_percent(rig);
    }
    stays_muted(rig, lossy);
    TEST_ASSERT_TRUE(answered(rig, "RRM;", "RRM01;"));
}

void muted_for_three_minutes() { muted_by_the_display(false); }
void muted_for_three_minutes_with_loss() { muted_by_the_display(true); }
void audio_off_for_three_minutes() { audio_off_at_the_radio_unit(false); }
void audio_off_for_three_minutes_with_loss() { audio_off_at_the_radio_unit(true); }

// The unit forgets the mute with each new call. After a call that the client makes by itself it is asked again
void muted_in_a_call(Rig &rig) {
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, 8000);
    TEST_ASSERT_TRUE(answered(rig, "RRM1;", "RRM11;"));
}

void next_call(Rig &rig) {
    ASSERT_WITHIN_MS(rig, 30000, rig.in_call() && radio_unit_call_state(rig.unit) == 2);
    rig.run(8000);
}

void the_mute_comes_back_after_the_unit_hung_up() {
    Rig rig;
    muted_in_a_call(rig);
    radio_unit_hang_up(rig.unit);
    ASSERT_WITHIN_MS(rig, 3000, !rig.in_call());
    next_call(rig);
    TEST_ASSERT_TRUE(silent(rig));
    TEST_ASSERT_TRUE(answered(rig, "RRM;", "RRM11;"));
}

void the_mute_comes_back_after_our_network_did() {
    Rig rig;
    muted_in_a_call(rig);
    lose_5_percent(rig);
    for (int i = 0; i < 3; ++i) {
        rig.network_down();
        rig.run(2000);
        rig.network_up();
        next_call(rig);
        TEST_ASSERT_TRUE(answered(rig, "RRM;", "RRM11;"));
        rig.run(2000);
        TEST_ASSERT_TRUE(silent(rig));
    }
}

void the_users_connect_starts_with_sound() {
    Rig rig;
    muted_in_a_call(rig);
    rig.disconnect();
    rig.run(2000);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.run(8000);
    TEST_ASSERT_TRUE(heard(rig));
    TEST_ASSERT_TRUE(answered(rig, "RRM;", "RRM00;"));
}

void a_mute_taken_back_between_two_calls_stays_off() {
    Rig rig;
    muted_in_a_call(rig);
    rig.network_down();
    rig.run(1000);
    rig.cat("RRM0;");
    rig.run(1000);
    rig.network_up();
    next_call(rig);
    TEST_ASSERT_TRUE(heard(rig));
    TEST_ASSERT_TRUE(answered(rig, "RRM;", "RRM00;"));
}

// What the call test reports about the stream
void loss_and_gaps_of_the_sound_are_counted() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    (void)rig.session.take_receive_stats();
    rig.run(10000);
    const rrc::ReceiveStats clean = rig.session.take_receive_stats();
    TEST_ASSERT_GREATER_THAN(450, clean.frames);
    TEST_ASSERT_EQUAL(0, clean.lost);
    TEST_ASSERT_LESS_THAN(100, clean.longest_gap_ms);
    TEST_ASSERT_FALSE(clean.keep_alive_only);

    lose_5_percent(rig);
    rig.run(20000);
    const rrc::ReceiveStats lossy = rig.session.take_receive_stats();
    TEST_ASSERT_GREATER_THAN(10, lossy.lost);
    TEST_ASSERT_GREATER_OR_EQUAL(40, lossy.longest_gap_ms);
    rig.to_unit.link.loss_permille = rig.to_client.link.loss_permille = 0;
    rig.run(1000);
    (void)rig.session.take_receive_stats();

    rig.to_client.link.cut = true;
    rig.run(3000);
    rig.to_client.link.cut = false;
    rig.run(1000);
    const rrc::ReceiveStats cut = rig.session.take_receive_stats();
    TEST_ASSERT_GREATER_OR_EQUAL(3000, cut.longest_gap_ms);
    TEST_ASSERT_GREATER_THAN(lossy.lost + 100, cut.lost);

    // The totals go on over the next call
    rig.disconnect();
    rig.run(2000);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    const rrc::ReceiveStats next = rig.session.take_receive_stats();
    TEST_ASSERT_GREATER_THAN(cut.frames, next.frames);
    TEST_ASSERT_GREATER_OR_EQUAL(cut.lost, next.lost);
    TEST_ASSERT_LESS_THAN(200, next.longest_gap_ms);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(muted_for_three_minutes);
    RUN_TEST(muted_for_three_minutes_with_loss);
    RUN_TEST(audio_off_for_three_minutes);
    RUN_TEST(audio_off_for_three_minutes_with_loss);
    RUN_TEST(the_mute_comes_back_after_the_unit_hung_up);
    RUN_TEST(the_mute_comes_back_after_our_network_did);
    RUN_TEST(the_users_connect_starts_with_sound);
    RUN_TEST(a_mute_taken_back_between_two_calls_stays_off);
    RUN_TEST(loss_and_gaps_of_the_sound_are_counted);
    return UNITY_END();
}

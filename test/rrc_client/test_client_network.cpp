// A bad network, a long call, and how little happens when nothing does
#include <algorithm>
#include <cmath>
#include <vector>

#include "client_test.h"

using rrc::ClientReason;
using rrc::ClientState;
using rig::contains;
using rig::count;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;

sim::Link bad_link() {
    return {.delay_ms = 20, .jitter_ms = 30, .loss_permille = 50, .duplicate_permille = 30, .reorder_permille = 50};
}

void ptt_and_cat_over_a_bad_network(uint32_t seed) {
    Rig rig({.seed = seed});
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.to_unit.link = bad_link();
    rig.to_client.link = bad_link();
    int worst_on = 0, worst_off = 0;
    unsigned asked = 0, answered = 0;
    for (int i = 0; i < 60; ++i) {
        rig.ptt(true);
        const int on = rig.run_until([&] { return rig.unit_ptt(); }, 3000);
        TEST_ASSERT_TRUE_MESSAGE(on >= 0, "PTT on lost");
        worst_on = std::max(worst_on, on);
        rig.run(200 + 97 * (i % 7));
        TEST_ASSERT_TRUE_MESSAGE(rig.unit_ptt(), "PTT dropped while the contact is closed");
        rig.ptt(false);
        const int off = rig.run_until([&] { return !rig.unit_ptt(); }, 5000);
        TEST_ASSERT_TRUE_MESSAGE(off >= 0, "PTT stuck");
        worst_off = std::max(worst_off, off);
        // Nothing late keys the radio again
        for (int t = 0; t < 1500; ++t) {
            rig.step();
            TEST_ASSERT_FALSE_MESSAGE(rig.unit_ptt(), "late PTT on after release");
        }
        rig.take_cat();
        rig.cat("FA;", 1);
        ++asked;
        rig.run(500);
        std::string replies = rig::display_cat(rig);
        // Lost or doubled, but never broken apart
        replies = rig::without(replies, "PS0;");
        const unsigned whole = count(replies, "FA00014074000;");
        answered += whole != 0;
        TEST_ASSERT_EQUAL_STRING("", rig::without(replies, "FA00014074000;").c_str());
    }
    printf("seed %u, 5 %% loss: PTT on at most %d ms, off at most %d ms, %u of %u CAT queries answered\n", seed,
           worst_on, worst_off, answered, asked);
    TEST_ASSERT_TRUE(rig.in_call());
    TEST_ASSERT_GREATER_OR_EQUAL(asked * 8 / 10, answered);
}

void bad_network() {
    for (const uint32_t seed : {1u, 2u, 3u}) {
        ptt_and_cat_over_a_bad_network(seed);
    }
}

// 20 ms pieces of the latest second in which the tone is missing or too loud
unsigned broken_pieces(const std::vector<int16_t> &sound) {
    constexpr size_t kPiece = 160;
    const double wanted = kAmplitude / std::sqrt(2.0);
    unsigned broken = 0;
    for (size_t at = 0; at + kPiece <= sound.size(); at += kPiece) {
        double sum = 0;
        for (size_t i = 0; i < kPiece; ++i) {
            sum += static_cast<double>(sound[at + i]) * sound[at + i];
        }
        const double rms = std::sqrt(sum / kPiece);
        broken += rms < wanted * 0.9 || rms > wanted * 1.1;
    }
    return broken;
}

void a_long_call(int ppm) {
    Rig rig;
    rig.clock_ppm = ppm;
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 700, kAmplitude);
    rig.run(3000);

    unsigned broken_first = 0, broken_last = 0, broken = 0;
    size_t sent_first = 0, sent_last = 0;
    constexpr int kMinutes = 30;
    for (int minute = 0; minute < kMinutes; ++minute) {
        const size_t sent = rig.to_unit.sent;
        unsigned in_minute = 0;
        for (int second = 0; second < 60; ++second) {
            rig.run(1000);
            in_minute += broken_pieces(rig.speaker);
        }
        broken += in_minute;
        if (minute == 0) {
            broken_first = in_minute;
            sent_first = rig.to_unit.sent - sent;
        }
        if (minute == kMinutes - 1) {
            broken_last = in_minute;
            sent_last = rig.to_unit.sent - sent;
        }
        TEST_ASSERT_TRUE(rig.in_call());
        rig.take_cat();
        radio_unit_take_cat(rig.unit);
        rig.logs.clear();
    }
    printf("%d min at %+d ppm: %u of %d pieces of 20 ms broken (first minute %u, last %u), %zu and %zu datagrams in "
           "the first and last minute\n",
           kMinutes, ppm, broken, kMinutes * 3000, broken_first, broken_last, sent_first, sent_last);
    TEST_ASSERT_EQUAL(static_cast<int>(ClientReason::kNone), static_cast<int>(rig.session.reason()));
    TEST_ASSERT_LESS_OR_EQUAL(100, broken);
    TEST_ASSERT_UINT_WITHIN(20, sent_first, sent_last);

    rig.cat("ID;");
    rig.run(500);
    TEST_ASSERT_TRUE(contains(rig.take_cat(), "ID020;"));

    // The other direction, five minutes of transmission
    rig.microphone_hz = 700;
    rig.ptt(true);
    rig.run(3000);
    unsigned heard_broken = 0;
    std::vector<int16_t> heard(8000);
    for (int second = 0; second < 300; ++second) {
        rig.run(1000);
        radio_unit_heard(rig.unit, heard.data(), heard.size());
        heard_broken += broken_pieces(heard);
        TEST_ASSERT_TRUE(rig.unit_ptt());
    }
    printf("5 min of transmission at %+d ppm: %u of 15000 pieces broken at the radio\n", ppm, heard_broken);
    TEST_ASSERT_LESS_OR_EQUAL(50, heard_broken);
    rig.ptt(false);
    ASSERT_WITHIN_MS(rig, 1000, !rig.unit_ptt());
}

void a_long_call_with_our_clock_fast() { a_long_call(100); }
void a_long_call_with_our_clock_slow() { a_long_call(-100); }

void nothing_happens_when_nothing_does() {
    Rig rig;
    rig.run(60000);
    TEST_ASSERT_EQUAL(0, rig.to_unit.sent);
    TEST_ASSERT_EQUAL(0, rig.resolves);
    TEST_ASSERT_EQUAL(0, rig.audio_wakes);
    rig.network_up();
    rig.run(60000);
    TEST_ASSERT_EQUAL(0, rig.to_unit.sent);
    TEST_ASSERT_EQUAL(0, rig.resolves);
    TEST_ASSERT_EQUAL(0, rig.audio_wakes);
    TEST_ASSERT_EQUAL(0, rig.statuses.size());

    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.run(5000);
    const size_t sent = rig.to_unit.sent;
    const unsigned wakes = rig.audio_wakes;
    const size_t statuses = rig.statuses.size();
    rig.run(60000);
    printf("in call with nothing going on: %zu datagrams and %u audio wake-ups a minute\n", rig.to_unit.sent - sent,
           rig.audio_wakes - wakes);
    TEST_ASSERT_EQUAL(statuses, rig.statuses.size());

    rig.disconnect();
    rig.run(5000);
    const size_t after = rig.to_unit.sent;
    const unsigned after_wakes = rig.audio_wakes;
    rig.run(60000);
    TEST_ASSERT_EQUAL(after, rig.to_unit.sent);
    TEST_ASSERT_EQUAL(after_wakes, rig.audio_wakes);
}

// The engine asks for the 100 ms timer only while there is something to time
void the_timer_runs_only_while_a_connection_is_wanted_or_ending() {
    Rig rig;
    rig.network_up();
    rig.run(60000);
    TEST_ASSERT_EQUAL(0, rig.timer_calls);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_GREATER_THAN(0, rig.timer_calls);
    rig.disconnect();
    rig.run(5000);
    const unsigned after = rig.timer_calls;
    rig.run(60000);
    TEST_ASSERT_EQUAL(after, rig.timer_calls);

    // Without the timer, what happens now and then is no sign that the engine stood still: the local key goes on
    rig.contacts.straight = true;
    rig.run(2000);
    rig.cat("ID;");
    rig.run(1000);
    TEST_ASSERT_GREATER_THAN(100.0, rig.speaker_tone(4000).rms);
    rig.contacts.straight = false;
    rig.run(1000);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
}

void a_refused_password_needs_no_timer() {
    Rig rig({.password = "wrong"});
    rig.network_up();
    rig.connect();
    ASSERT_WITHIN_MS(rig, 10000, rig.session.reason() == ClientReason::kWrongPassword);
    rig.run(5000);
    const unsigned after = rig.timer_calls;
    rig.run(60000);
    TEST_ASSERT_EQUAL(after, rig.timer_calls);
}

// Whatever the serial port brings, also with nobody to take it: the call to cat_input() returns
void cat_without_a_call_does_not_hold_the_engine() {
    Rig rig;
    std::string flood;
    for (int i = 0; i < 400; ++i) {
        flood += "FA00014074000;ID;IF;PS1;RRM1;";
    }
    flood += std::string(2000, 'x') + ";" + std::string(2000, 'x');
    rig.cat(flood, flood.size());  // Before the network
    rig.network_up();
    rig.cat(flood, 64);  // Before the user's connect
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.to_unit.link.loss_permille = 1000;
    rig.cat(flood, flood.size());  // A radio unit that does not answer
    rig.network_down();
    rig.cat(flood, 64);
    rig.network_up();
    rig.to_unit.link.loss_permille = 0;
    TEST_ASSERT_TRUE(rig.run_until([&] { return rig.in_call(); }, 120000) >= 0);
    rig.run(5000);
    rig.take_cat();
    rig.cat(";ID;");
    rig.run(1000);
    TEST_ASSERT_TRUE(contains(rig.take_cat(), "ID020;"));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(bad_network);
    RUN_TEST(a_long_call_with_our_clock_fast);
    RUN_TEST(a_long_call_with_our_clock_slow);
    RUN_TEST(nothing_happens_when_nothing_does);
    RUN_TEST(the_timer_runs_only_while_a_connection_is_wanted_or_ending);
    RUN_TEST(a_refused_password_needs_no_timer);
    RUN_TEST(cat_without_a_call_does_not_hold_the_engine);
    return UNITY_END();
}

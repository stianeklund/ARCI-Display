// The speaker around PTT: full duplex, and the mute delay after PTT off, in milliseconds at every rate of the coding
#include <cstdlib>
#include <initializer_list>
#include <vector>

#include "client_test.h"

using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;
constexpr unsigned kQuality8k = 0, kQuality12k = 4, kQuality16k = 8, kQuality24k = 11;

// A call in which the radio unit goes on with its sound while it transmits, a tone of the radio in it
void call_with_monitor(Rig &rig, unsigned quality = kQuality8k) {
    radio_unit_set_audio_quality(rig.unit, quality);
    radio_unit_set_continuous_audio(rig.unit, true);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    radio_unit_set_tone(rig.unit, 1000, kAmplitude);
    rig.run(1500);
}

bool heard(const Rig &rig) {
    return rig.speaker_tone(100).rms > 4000;
}

bool silent(const Rig &rig) {
    return rig.speaker_tone(100).rms < 50;
}

void key(Rig &rig) {
    rig.ptt(true);
    rig.run(1000);
    TEST_ASSERT_TRUE(rig.unit_ptt());
}

// Milliseconds from now until the speaker has sound again
int until_sound(Rig &rig) {
    for (int ms = 1; ms <= 2000; ++ms) {
        rig.step();
        for (const int16_t sample : rig.speaker_sound(1)) {
            if (std::abs(static_cast<int>(sample)) > 1000) {
                return ms;
            }
        }
    }
    return -1;
}

int mute_after_ptt(Rig &rig, uint16_t delay_ms) {
    rig.session.set_speaker_mute(false, delay_ms);
    key(rig);
    TEST_ASSERT_TRUE(silent(rig));
    rig.ptt(false);
    const int ms = until_sound(rig);
    TEST_ASSERT_GREATER_THAN(0, ms);
    rig.run(1000);
    TEST_ASSERT_TRUE(heard(rig));
    return ms;
}

void muted_with_ptt_by_default() {
    Rig rig;
    call_with_monitor(rig);
    TEST_ASSERT_TRUE(heard(rig));
    key(rig);
    TEST_ASSERT_TRUE(silent(rig));
    rig.ptt(false);
    rig.run(500);
    TEST_ASSERT_TRUE(heard(rig));
}

void heard_with_full_duplex() {
    Rig rig({.full_duplex = true, .ptt_off_mute_ms = 500});
    call_with_monitor(rig);
    rig.ptt(true);
    rig.run(1500);
    TEST_ASSERT_TRUE(rig.unit_ptt());
    TEST_ASSERT_EQUAL(0, rig::broken_pieces(rig.speaker_sound(1000), kAmplitude));
    rig.ptt(false);
    rig.run(1000);
    TEST_ASSERT_EQUAL(0, rig::broken_pieces(rig.speaker_sound(1000), kAmplitude));
}

void the_delay_is_in_milliseconds_at_every_rate() {
    for (const unsigned quality : {kQuality8k, kQuality12k, kQuality16k, kQuality24k}) {
        Rig rig;
        call_with_monitor(rig, quality);
        const int without = mute_after_ptt(rig, 0);
        for (const uint16_t delay_ms : {50, 200, 500}) {
            const int with = mute_after_ptt(rig, delay_ms);
            printf("%5u Hz, delay %3u ms: %3d ms muted, %3d ms more than without\n", radio_unit_rate_hz(rig.unit),
                   delay_ms, with, with - without);
            TEST_ASSERT_INT_WITHIN(12, delay_ms, with - without);
        }
    }
}

// The stored settings reach a call through Session::configure() too
void the_settings_of_init_hold() {
    Rig plain;
    call_with_monitor(plain, kQuality16k);
    key(plain);
    plain.ptt(false);
    const int without = until_sound(plain);

    Rig rig({.ptt_off_mute_ms = 300});
    call_with_monitor(rig, kQuality16k);
    key(rig);
    rig.ptt(false);
    TEST_ASSERT_INT_WITHIN(12, 300, until_sound(rig) - without);
}

void full_duplex_changes_with_ptt_held() {
    Rig rig;
    call_with_monitor(rig);
    key(rig);
    rig.session.set_speaker_mute(true, 0);
    TEST_ASSERT_LESS_THAN(20, until_sound(rig));
    rig.run(500);
    TEST_ASSERT_TRUE(heard(rig));
    rig.session.set_speaker_mute(false, 0);
    rig.run(150);
    TEST_ASSERT_TRUE(silent(rig));
    rig.ptt(false);
    rig.run(500);
    TEST_ASSERT_TRUE(heard(rig));
}

void full_duplex_or_no_delay_ends_a_running_delay() {
    for (const bool full_duplex : {true, false}) {
        Rig rig({.ptt_off_mute_ms = 500});
        call_with_monitor(rig);
        key(rig);
        rig.ptt(false);
        rig.run(200);
        TEST_ASSERT_TRUE(silent(rig));
        rig.session.set_speaker_mute(full_duplex, full_duplex ? 500 : 0);
        TEST_ASSERT_LESS_THAN(20, until_sound(rig));
    }
}

// What the engine does at any change of a setting
void telling_the_settings_again_leaves_a_running_delay() {
    Rig rig({.ptt_off_mute_ms = 500});
    call_with_monitor(rig);
    key(rig);
    rig.ptt(false);
    const int whole = until_sound(rig);
    key(rig);
    rig.ptt(false);
    rig.run(300);
    rig.session.set_speaker_mute(false, 500);
    TEST_ASSERT_INT_WITHIN(15, whole - 300, until_sound(rig));
}

void ptt_again_in_the_delay_gets_a_whole_new_one() {
    Rig rig({.ptt_off_mute_ms = 400});
    call_with_monitor(rig);
    key(rig);
    rig.ptt(false);
    const int whole = until_sound(rig);
    key(rig);
    rig.ptt(false);
    rig.run(250);
    rig.ptt(true);
    rig.run(600);  // Longer than was left
    TEST_ASSERT_TRUE(silent(rig));
    rig.ptt(false);
    TEST_ASSERT_INT_WITHIN(15, whole, until_sound(rig));
}

void the_delay_keeps_its_time_through_a_change_of_rate() {
    for (const unsigned after : {kQuality24k, kQuality8k}) {
        Rig rig({.ptt_off_mute_ms = 500});
        const unsigned before = after == kQuality8k ? kQuality24k : kQuality8k;
        call_with_monitor(rig, before);
        key(rig);
        rig.ptt(false);
        const int whole = until_sound(rig);
        key(rig);
        rig.ptt(false);
        rig.run(150);
        radio_unit_set_audio_quality(rig.unit, after);
        const int rest = until_sound(rig);
        printf("rate changed in the delay: %d ms muted, %d ms without the change\n", 150 + rest, whole);
        TEST_ASSERT_INT_WITHIN(60, whole, 150 + rest);  // The change itself may leave a gap
    }
}

enum class End { kUser, kUnit, kNetwork };

// With PTT held, or in the mute delay
void a_call_that_ends_does_not_leave_the_speaker_muted() {
    for (const End end : {End::kUser, End::kUnit, End::kNetwork}) {
        for (const bool held : {true, false}) {
            Rig rig({.ptt_off_mute_ms = 500});
            call_with_monitor(rig);
            key(rig);
            if (!held) {
                rig.ptt(false);
                rig.run(50);
            }
            if (end == End::kUser) {
                rig.disconnect();
            } else if (end == End::kUnit) {
                radio_unit_hang_up(rig.unit);
            } else {
                rig.network_down();
            }
            ASSERT_WITHIN_MS(rig, 2000, !rig.in_call());
            rig.ptt(false);
            if (end == End::kNetwork) {
                rig.network_up();
            }
            rig.run(5000);
            if (!rig.in_call()) {
                TEST_ASSERT_TRUE(rig.connect_and_wait());
            }
            rig.run(1000);
            TEST_ASSERT_TRUE(heard(rig));
        }
    }
}

void the_sidetone_is_heard_through_the_mute() {
    Rig rig({.ptt_off_mute_ms = 500});
    call_with_monitor(rig);
    key(rig);
    TEST_ASSERT_TRUE(silent(rig));
    rig.contacts.straight = true;
    rig.run(200);
    TEST_ASSERT_GREATER_THAN(200.0, rig.speaker_tone(100).rms);
    rig.contacts.straight = false;
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(muted_with_ptt_by_default);
    RUN_TEST(heard_with_full_duplex);
    RUN_TEST(the_delay_is_in_milliseconds_at_every_rate);
    RUN_TEST(the_settings_of_init_hold);
    RUN_TEST(full_duplex_changes_with_ptt_held);
    RUN_TEST(full_duplex_or_no_delay_ends_a_running_delay);
    RUN_TEST(telling_the_settings_again_leaves_a_running_delay);
    RUN_TEST(ptt_again_in_the_delay_gets_a_whole_new_one);
    RUN_TEST(the_delay_keeps_its_time_through_a_change_of_rate);
    RUN_TEST(a_call_that_ends_does_not_leave_the_speaker_muted);
    RUN_TEST(the_sidetone_is_heard_through_the_mute);
    return UNITY_END();
}

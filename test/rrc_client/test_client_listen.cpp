// The listening filter in the client: on the speaker, the PC or both, never on the sound tap or the sidetone
#include <algorithm>
#include <cstdlib>
#include <utility>

#include "client_test.h"
#include "gain_ramp.h"

using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

constexpr int kAmplitude = 8000;
constexpr double kRms = kAmplitude / 1.41421356;

// Who hears the filter: the speaker, the PC
constexpr std::pair<bool, bool> kOutputs[] = {{true, false}, {false, false}, {false, true}, {true, true}};

int largest_step(const std::vector<int16_t> &sound) {
    int most = 0;
    for (size_t i = 1; i < sound.size(); ++i) {
        most = std::max(most, std::abs(sound[i] - sound[i - 1]));
    }
    return most;
}

void same_sound(const std::vector<int16_t> &expected, const std::vector<int16_t> &sound) {
    TEST_ASSERT_EQUAL(expected.size(), sound.size());
    TEST_ASSERT_EQUAL_INT16_ARRAY(expected.data(), sound.data(), expected.size());
}

// Two boards that differ in the filter alone
struct Pair {
    Rig filtered;
    Rig plain;

    void run(uint32_t ms) {
        filtered.run(ms);
        plain.run(ms);
    }
    void connect(int tone_hz) {
        TEST_ASSERT_TRUE(filtered.connect_and_wait());
        TEST_ASSERT_TRUE(plain.connect_and_wait());
        radio_unit_set_tone(filtered.unit, tone_hz, kAmplitude);
        radio_unit_set_tone(plain.unit, tone_hz, kAmplitude);
        run(2000);
    }
};

void as_at_start_the_speaker_is_filtered_and_the_pc_is_not() {
    Pair rigs;
    rigs.connect(1500);
    same_sound(rigs.plain.speaker_sound(500), rigs.filtered.speaker_sound(500));
    TEST_ASSERT_TRUE(rigs.filtered.listen.set(500, 800));
    rigs.run(1500);
    printf("1500 Hz outside 500 to 800: speaker rms %.1f, tap %.0f\n", rigs.filtered.speaker_tone().rms,
           rigs.filtered.radio_tone().rms);
    TEST_ASSERT_LESS_THAN(kRms / 100, rigs.filtered.speaker_tone().rms);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rigs.filtered.radio_tone().rms);
    same_sound(rigs.plain.radio_sound(1000), rigs.filtered.radio_sound(1000));
    same_sound(rigs.plain.pc_sound(1000), rigs.filtered.pc_sound(1000));
    same_sound(rigs.plain.radio_sound(1000), rigs.plain.pc_sound(1000));

    TEST_ASSERT_TRUE(rigs.filtered.listen.set(1300, 1700));
    rigs.run(1500);
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rigs.filtered.speaker_tone().rms);

    rigs.filtered.listen.off();
    rigs.run(1500);
    same_sound(rigs.plain.speaker_sound(1000), rigs.filtered.speaker_sound(1000));
    same_sound(rigs.plain.radio_sound(1000), rigs.filtered.radio_sound(1000));
}

void each_output_hears_what_is_chosen_for_it() {
    Pair rigs;
    rigs.connect(1500);
    for (const bool on : {true, false}) {
        if (on) {
            TEST_ASSERT_TRUE(rigs.filtered.listen.set(500, 800));
        } else {
            rigs.filtered.listen.off();
        }
        for (const auto &[speaker, pc] : kOutputs) {
            rigs.filtered.listen.set_outputs(speaker, pc);
            rigs.run(1500);
            printf("filter %d, speaker %d, PC %d: speaker rms %.0f, PC %.0f\n", on, speaker, pc,
                   rigs.filtered.speaker_tone().rms, rigs.filtered.pc_tone().rms);
            if (on && speaker) {
                TEST_ASSERT_LESS_THAN(kRms / 100, rigs.filtered.speaker_tone().rms);
            } else {
                same_sound(rigs.plain.speaker_sound(500), rigs.filtered.speaker_sound(500));
            }
            if (on && pc) {
                TEST_ASSERT_LESS_THAN(kRms / 100, rigs.filtered.pc_tone().rms);
            } else {
                same_sound(rigs.plain.pc_sound(500), rigs.filtered.pc_sound(500));
            }
            same_sound(rigs.plain.radio_sound(1000), rigs.filtered.radio_sound(1000));  // The change too
        }
    }
}

// The PC's volume holds for what the filter lets through, and for nothing else
void the_pc_volume_holds_for_the_filtered_sound_too() {
    Pair rigs;
    TEST_ASSERT_TRUE(rigs.filtered.listen.set(500, 800));
    TEST_ASSERT_TRUE(rigs.plain.listen.set(500, 800));
    rigs.filtered.listen.set_outputs(true, true);
    rigs.plain.listen.set_outputs(true, true);
    rigs.filtered.session.set_pc_volume(12);  // 20 dB down
    rigs.connect(650);
    const std::vector<int16_t> filtered = rigs.plain.pc_sound(500);
    std::vector<int16_t> scaled = filtered;
    for (int16_t &sample : scaled) {
        sample = static_cast<int16_t>(sample * rrc::volume_gain(12) >> 15);
    }
    same_sound(scaled, rigs.filtered.pc_sound(500));
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rigs.plain.pc_tone().rms);
    same_sound(rigs.plain.speaker_sound(500), rigs.filtered.speaker_sound(500));
    same_sound(rigs.plain.radio_sound(500), rigs.filtered.radio_sound(500));
}

// A tone in the passband and one outside it, while the outputs go from one choice to the other
void changing_who_hears_it_makes_no_click() {
    for (const int hz : {650, 1500}) {
        Pair rigs;
        TEST_ASSERT_TRUE(rigs.filtered.listen.set(500, 800));
        rigs.connect(hz);
        const int tone = largest_step(rigs.plain.speaker_sound(500));
        int speaker = 0, pc = 0;
        for (const auto &[to_speaker, to_pc] : {std::pair{false, false}, {true, false}, {true, true}, {false, true},
                                                {true, false}, {false, false}, {true, true}, {false, false}}) {
            rigs.filtered.listen.set_outputs(to_speaker, to_pc);
            rigs.run(200);
            speaker = std::max(speaker, largest_step(rigs.filtered.speaker_sound(200)));
            pc = std::max(pc, largest_step(rigs.filtered.pc_sound(200)));
        }
        printf("%d Hz while the outputs change: largest step speaker %d, PC %d, the tone alone %d\n", hz, speaker, pc,
               tone);
        TEST_ASSERT_LESS_OR_EQUAL(tone * 11 / 10, speaker);
        TEST_ASSERT_LESS_OR_EQUAL(tone * 11 / 10, pc);
    }
}

// While it replaces the sound, the speaker and the PC are what they are without a filter: not filtered, and not later
void the_sidetone_is_neither_filtered_nor_delayed() {
    Pair rigs;
    TEST_ASSERT_TRUE(rigs.filtered.listen.set(2000, 3000));
    rigs.filtered.sidetone.set_pc(14);
    rigs.plain.sidetone.set_pc(14);
    rigs.connect(2500);
    for (const auto &[speaker, pc] : kOutputs) {
        rigs.filtered.listen.set_outputs(speaker, pc);
        rigs.run(1000);
        rigs.filtered.contacts.straight = true;
        rigs.plain.contacts.straight = true;
        rigs.run(600);
        TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, rigs.filtered.speaker_tone(300).hz);
        TEST_ASSERT_GREATER_THAN(200.0, rigs.filtered.speaker_tone(300).rms);
        TEST_ASSERT_DOUBLE_WITHIN(20.0, 600.0, rigs.filtered.pc_tone(300).hz);
        TEST_ASSERT_GREATER_THAN(200.0, rigs.filtered.pc_tone(300).rms);
        same_sound(rigs.plain.speaker_sound(400), rigs.filtered.speaker_sound(400));
        same_sound(rigs.plain.pc_sound(400), rigs.filtered.pc_sound(400));
        rigs.filtered.contacts.straight = false;
        rigs.plain.contacts.straight = false;
        rigs.run(3000);
        TEST_ASSERT_DOUBLE_WITHIN(15.0, 2500.0, rigs.filtered.speaker_tone().hz);
        TEST_ASSERT_DOUBLE_WITHIN(15.0, 2500.0, rigs.filtered.pc_tone().hz);
    }
}

void the_filter_holds_over_calls_and_another_radio_unit() {
    Rig rig;
    TEST_ASSERT_TRUE(rig.listen.set(500, 800));  // Before there is a connection
    const auto heard = [&rig](int hz) {
        radio_unit_set_tone(rig.unit, hz, kAmplitude);
        rig.run(2000);
        TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, rig.radio_tone().rms);
        return rig.speaker_tone().rms;
    };
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_LESS_THAN(kRms / 100, heard(1500));
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, heard(650));
    rig.disconnect();
    rig.run(3000);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_LESS_THAN(kRms / 100, heard(1500));

    rig.disconnect();
    rig.run(3000);
    rig.replace_unit("another");
    rrc::ClientSettings settings = rig.settings();
    settings.password = {'a', 'n', 'o', 't', 'h', 'e', 'r'};
    TEST_ASSERT_TRUE(rig.session.configure(settings, rig.now));
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    TEST_ASSERT_LESS_THAN(kRms / 100, heard(1500));
    TEST_ASSERT_DOUBLE_WITHIN(kRms * 0.1, kRms, heard(650));
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(as_at_start_the_speaker_is_filtered_and_the_pc_is_not);
    RUN_TEST(each_output_hears_what_is_chosen_for_it);
    RUN_TEST(the_pc_volume_holds_for_the_filtered_sound_too);
    RUN_TEST(changing_who_hears_it_makes_no_click);
    RUN_TEST(the_sidetone_is_neither_filtered_nor_delayed);
    RUN_TEST(the_filter_holds_over_calls_and_another_radio_unit);
    return UNITY_END();
}

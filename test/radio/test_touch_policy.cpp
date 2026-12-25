#include "touch_policy.h"

#include <cstring>
#include <initializer_list>

#include "unity.h"

using namespace radio;
using Kind = TouchResult::Kind;

namespace {

constexpr int kLsb = 1, kUsb = 2, kCw = 3, kFm = 4, kAm = 5, kFsk = 6, kCwR = 7, kFskR = 9;
constexpr Touch kAll[] = {Touch::Vox,        Touch::Xvtr,  Touch::Tuner,          Touch::Processor,    Touch::Preamp,
                          Touch::Attenuator, Touch::Notch, Touch::NoiseReduction, Touch::NoiseBlanker, Touch::Mode,
                          Touch::Data,       Touch::Band,  Touch::Agc,            Touch::Split,        Touch::Rit,
                          Touch::Xit,        Touch::Antenna, Touch::Filter,       Touch::Frequency,    Touch::TunerOut,
                          Touch::TunerIn,    Touch::Tune};

TouchState receiving(int cat_mode = kUsb) {
    return {.link = true,
            .cat_mode = cat_mode,
            .values = {.vox = 0, .processor = 0, .preamp = 0, .attenuator = 0, .notch = 0, .noise_reduction = 0,
                       .noise_blanker = 0, .data = 0, .split = 0, .rit = 0, .xit = 0, .antenna = 0, .filter = 1, .tuner = 0}};
}

void expect_commands(const char *commands, const TouchResult &result) {
    TEST_ASSERT_EQUAL_INT(Kind::Send, result.kind);
    TEST_ASSERT_EQUAL_STRING(commands, result.commands.data());
}

void expect_no_commands(Kind kind, const TouchState &state, Touch key) {
    const TouchResult result = touch(key, state);
    TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(kind), static_cast<int>(result.kind), "kind");
    TEST_ASSERT_EQUAL_STRING("", result.commands.data());
    TEST_ASSERT_TRUE(result.values == state.values);
}

// Taps until the value is back at the start. Nothing but this value may change
void expect_steps(TouchState state, Touch key, int RadioValues::*field, std::initializer_list<const char *> commands) {
    const RadioValues start = state.values;
    for (const char *expected : commands) {
        const TouchResult result = touch(key, state);
        expect_commands(expected, result);
        RadioValues others = result.values;
        others.*field = state.values.*field;
        TEST_ASSERT_TRUE(others == state.values);
        TEST_ASSERT_FALSE(result.values == state.values);
        state.values = result.values;
    }
    TEST_ASSERT_TRUE(start == state.values);
}

void test_on_and_off_with_a_question_at_the_end() {
    expect_steps(receiving(), Touch::Vox, &RadioValues::vox, {"VX1;VX;", "VX0;VX;"});
    expect_steps(receiving(kCw), Touch::Vox, &RadioValues::vox, {"VX1;VX;", "VX0;VX;"});
    expect_steps(receiving(), Touch::Processor, &RadioValues::processor, {"PR1;PR;", "PR0;PR;"});
    expect_steps(receiving(), Touch::Preamp, &RadioValues::preamp, {"PA1;PA;", "PA0;PA;"});
    expect_steps(receiving(), Touch::Attenuator, &RadioValues::attenuator, {"RA01;RA;", "RA00;RA;"});
    expect_steps(receiving(), Touch::Rit, &RadioValues::rit, {"RT1;RT;", "RT0;RT;"});
    expect_steps(receiving(), Touch::Xit, &RadioValues::xit, {"XT1;XT;", "XT0;XT;"});
    expect_steps(receiving(), Touch::Antenna, &RadioValues::antenna, {"AN199;AN;", "AN099;AN;"});
}

void test_noise_reduction_and_blanker_step_through_their_kinds() {
    expect_steps(receiving(), Touch::NoiseReduction, &RadioValues::noise_reduction,
                 {"NR1;NR;", "NR2;NR;", "NR0;NR;"});
    expect_steps(receiving(), Touch::NoiseBlanker, &RadioValues::noise_blanker,
                 {"NB1;NB;", "NB2;NB;", "NB3;NB;", "NB0;NB;"});
}

void test_notch_has_no_auto_in_cw() {
    expect_steps(receiving(), Touch::Notch, &RadioValues::notch, {"NT10;NT;", "NT20;NT;", "NT21;NT;", "NT00;NT;"});
    for (const int mode : {kCw, kCwR}) {
        expect_steps(receiving(mode), Touch::Notch, &RadioValues::notch, {"NT20;NT;", "NT21;NT;", "NT00;NT;"});
    }
}

void test_notch_does_not_work_in_am_and_fm() {
    expect_no_commands(Kind::Nothing, receiving(kAm), Touch::Notch);
    expect_no_commands(Kind::Nothing, receiving(kFm), Touch::Notch);
}

void test_filter_asks_for_the_edges_of_its_kind_of_mode() {
    expect_steps(receiving(), Touch::Filter, &RadioValues::filter, {"FL2;FL;SH;SL;", "FL1;FL;SH;SL;"});
    expect_steps(receiving(kCw), Touch::Filter, &RadioValues::filter, {"FL2;FL;FW;", "FL1;FL;FW;"});
    expect_steps(receiving(kFskR), Touch::Filter, &RadioValues::filter, {"FL2;FL;FW;", "FL1;FL;FW;"});
}

void test_data_ends_the_processor() {
    for (const int mode : {kLsb, kUsb, kFm, kAm}) {
        TouchState state = receiving(mode);
        state.values.processor = 1;
        TouchResult result = touch(Touch::Data, state);
        expect_commands("DA1;DA;PR;", result);
        TEST_ASSERT_EQUAL_INT(1, result.values.data);
        TEST_ASSERT_EQUAL_INT(0, result.values.processor);

        state.values = result.values;
        result = touch(Touch::Data, state);
        expect_commands("DA0;DA;PR;", result);
        TEST_ASSERT_EQUAL_INT(0, result.values.data);
        TEST_ASSERT_EQUAL_INT(0, result.values.processor);
    }
}

void test_data_does_not_work_in_cw_and_fsk() {
    for (const int mode : {kCw, kCwR, kFsk, kFskR}) expect_no_commands(Kind::Nothing, receiving(mode), Touch::Data);
}

void test_processor_does_not_work_in_fsk_and_data() {
    expect_no_commands(Kind::Nothing, receiving(kFsk), Touch::Processor);
    expect_no_commands(Kind::Nothing, receiving(kFskR), Touch::Processor);
    TouchState state = receiving();
    state.values.data = 1;
    expect_no_commands(Kind::Nothing, state, Touch::Processor);
}

void test_processor_key_opens_and_closes_the_carrier_in_cw() {
    for (const int mode : {kCw, kCwR}) {
        TouchState state = receiving(mode);
        const TouchResult result = touch(Touch::Processor, state);
        expect_commands("UICG;", result);
        TEST_ASSERT_TRUE(result.values == state.values);
        state.carrier_open = true;
        expect_no_commands(Kind::CloseCarrier, state, Touch::Processor);
    }
}

void test_split_uses_the_other_vfo_to_transmit() {
    TouchState state = receiving();
    expect_steps(state, Touch::Split, &RadioValues::split, {"FR0;FT1;FR;FT;", "FT0;FR;FT;"});
    state.receive = Vfo::B;
    expect_steps(state, Touch::Split, &RadioValues::split, {"FR1;FT0;FR;FT;", "FT1;FR;FT;"});
}

void test_split_does_nothing_on_a_memory_channel() {
    TouchState state = receiving();
    state.receive = Vfo::Memory;
    expect_no_commands(Kind::Nothing, state, Touch::Split);
    state.values.split = 1;
    expect_no_commands(Kind::Nothing, state, Touch::Split);
}

void test_choices_that_do_not_exist_yet_send_nothing() {
    for (const Touch key : {Touch::Xvtr, Touch::Mode, Touch::Band, Touch::Agc, Touch::Frequency}) {
        expect_no_commands(Kind::Nothing, receiving(), key);
    }
}

void test_tuner_key_opens_its_choice() {
    expect_no_commands(Kind::Open, receiving(), Touch::Tuner);
    TouchState state = receiving();
    state.values.tuner = -1;
    expect_no_commands(Kind::Open, state, Touch::Tuner);
    state.transmitting = true;
    state.tuning = true;  // To stop it
    expect_no_commands(Kind::Open, state, Touch::Tuner);
}

void expect_tuner(const TouchState &state, Touch key, const char *commands, int shown) {
    const TouchResult result = touch(key, state);
    expect_commands(commands, result);
    RadioValues expected = state.values;
    expected.tuner = shown;
    TEST_ASSERT_TRUE(result.values == expected);
}

void test_tuner_goes_in_and_out() {
    TouchState state = receiving();
    expect_tuner(state, Touch::TunerIn, "AC010;AC;", 0b010);
    expect_tuner(state, Touch::TunerOut, "AC000;AC;", 0);
    state.values.tuner = -1;  // Both can be chosen before the state is known
    expect_tuner(state, Touch::TunerIn, "AC010;AC;", 0b010);
    expect_tuner(state, Touch::TunerOut, "AC000;AC;", 0);
    state.values.tuner = 0b111;  // The receive path cannot be set
    expect_tuner(state, Touch::TunerIn, "AC010;AC;", 0b011);
    expect_tuner(state, Touch::TunerOut, "AC000;AC;", 0b001);
}

void test_tune_puts_the_tuner_in_and_shows_no_tuning_yet() {
    TouchState state = receiving();
    expect_tuner(state, Touch::Tune, "AC111;AC;", 0b010);
    state.values.tuner = -1;
    expect_tuner(state, Touch::Tune, "AC111;AC;", 0b010);
    state.values.tuner = 0b011;
    expect_tuner(state, Touch::Tune, "AC111;AC;", 0b011);
}

void test_tune_stops_while_tuning() {
    TouchState state = receiving();
    state.tuning = true;
    for (const bool transmitting : {false, true}) {
        state.transmitting = transmitting;
        state.values.tuner = 0b111;
        expect_tuner(state, Touch::Tune, "AC010;AC;", 0b011);
    }
}

void test_tuner_is_in_when_it_is_in_the_transmit_path() {
    for (const int in : {0b010, 0b011, 0b110, 0b111}) TEST_ASSERT_TRUE(tuner_in(in));
    for (const int out : {-1, 0b000, 0b001, 0b100, 0b101}) TEST_ASSERT_FALSE(tuner_in(out));
}

void test_a_choice_closes_when_its_reason_is_gone() {
    for (const Touch key : kAll) TEST_ASSERT_TRUE(choice_stays_open(key, receiving()));
    TouchState state = receiving();
    state.locked = true;  // The choice says why it does nothing
    TEST_ASSERT_TRUE(choice_stays_open(Touch::Tuner, state));
    state = receiving();
    state.transmitting = true;
    TEST_ASSERT_TRUE(choice_stays_open(Touch::Tuner, state));
    TEST_ASSERT_FALSE(choice_stays_open(Touch::Mode, state));
    state.transmitting = false;
    state.tuning = true;
    TEST_ASSERT_TRUE(choice_stays_open(Touch::Tuner, state));
    TEST_ASSERT_FALSE(choice_stays_open(Touch::Band, state));
    state = receiving();
    state.link = false;
    for (const Touch key : kAll) TEST_ASSERT_FALSE(choice_stays_open(key, state));
}

void test_a_value_that_is_not_known_is_only_asked_for() {
    TouchState state = receiving();
    state.values = {};
    const auto expect_question = [&](Touch key, const char *question) {
        const TouchResult result = touch(key, state);
        expect_commands(question, result);
        TEST_ASSERT_TRUE(result.values == state.values);
    };
    expect_question(Touch::Vox, "VX;");
    expect_question(Touch::Preamp, "PA;");
    expect_question(Touch::Attenuator, "RA;");
    expect_question(Touch::Notch, "NT;");
    expect_question(Touch::NoiseReduction, "NR;");
    expect_question(Touch::NoiseBlanker, "NB;");
    expect_question(Touch::Data, "DA;PR;");
    expect_question(Touch::Split, "FR;FT;");
    expect_question(Touch::Rit, "RT;");
    expect_question(Touch::Xit, "XT;");
    expect_question(Touch::Antenna, "AN;");
    expect_question(Touch::Filter, "FL;SH;SL;");
    state.values.data = 0;
    expect_question(Touch::Processor, "PR;");
    state.values.attenuator = 7;
    expect_question(Touch::Attenuator, "RA;");
}

void test_keys_that_need_the_mode_wait_for_it() {
    for (const Touch key : {Touch::Processor, Touch::Data, Touch::Notch}) {
        expect_no_commands(Kind::Nothing, receiving(0), key);
    }
}

void test_everything_is_refused_when_locked_or_without_link() {
    for (const Touch key : kAll) {
        TouchState state = receiving();
        state.locked = true;
        expect_no_commands(Kind::Locked, state, key);
        state.link = false;
        state.transmitting = true;
        expect_no_commands(Kind::LinkLost, state, key);
    }
}

void test_refused_on_air() {
    for (const Touch key : kAll) {
        bool refused = false;
        for (const Touch other : {Touch::Band, Touch::Mode, Touch::Data, Touch::Antenna, Touch::Split, Touch::Xit,
                                  Touch::Frequency}) {
            refused |= key == other;
        }
        TouchState transmitting = receiving(), tuning = receiving();
        transmitting.transmitting = true;
        tuning.tuning = true;
        TEST_ASSERT_EQUAL(refused || key == Touch::Tune, touch(key, transmitting).kind == Kind::OnAir);
        TEST_ASSERT_EQUAL(refused, touch(key, tuning).kind == Kind::OnAir);
        tuning.transmitting = true;  // As it is while the tuner works
        TEST_ASSERT_EQUAL(refused, touch(key, tuning).kind == Kind::OnAir);
    }
}

// AC with a last digit of 1 makes the radio transmit
void test_only_tune_starts_the_tuner() {
    for (const Touch key : kAll) {
        for (int mode = 0; mode <= 9; mode++) {
            for (const int tuner : {-1, 0b000, 0b010, 0b011, 0b111}) {
                for (const int on_air : {0b00, 0b01, 0b10, 0b11}) {
                    TouchState state = receiving(mode);
                    state.values.tuner = tuner;
                    state.tuning = (on_air & 0b01) != 0;
                    state.transmitting = (on_air & 0b10) != 0;
                    const TouchResult result = touch(key, state);
                    const char *start = std::strstr(result.commands.data(), "AC111;");
                    TEST_ASSERT_EQUAL(key == Touch::Tune && on_air == 0, start != nullptr);
                    TEST_ASSERT_NULL(start != nullptr ? std::strstr(start + 1, "AC111;") : nullptr);
                    for (const char *other : {"AC001;", "AC011;", "AC101;"}) {
                        TEST_ASSERT_NULL(std::strstr(result.commands.data(), other));
                    }
                }
            }
        }
    }
}

void test_refusals_have_a_text() {
    TEST_ASSERT_EQUAL_STRING("LOCKED", refusal_text(Kind::Locked));
    TEST_ASSERT_EQUAL_STRING("ON AIR", refusal_text(Kind::OnAir));
    TEST_ASSERT_EQUAL_STRING("LINK LOST", refusal_text(Kind::LinkLost));
    for (const Kind kind : {Kind::Nothing, Kind::Send, Kind::CloseCarrier, Kind::Open}) {
        TEST_ASSERT_EQUAL_STRING("", refusal_text(kind));
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_on_and_off_with_a_question_at_the_end);
    RUN_TEST(test_noise_reduction_and_blanker_step_through_their_kinds);
    RUN_TEST(test_notch_has_no_auto_in_cw);
    RUN_TEST(test_notch_does_not_work_in_am_and_fm);
    RUN_TEST(test_filter_asks_for_the_edges_of_its_kind_of_mode);
    RUN_TEST(test_data_ends_the_processor);
    RUN_TEST(test_data_does_not_work_in_cw_and_fsk);
    RUN_TEST(test_processor_does_not_work_in_fsk_and_data);
    RUN_TEST(test_processor_key_opens_and_closes_the_carrier_in_cw);
    RUN_TEST(test_split_uses_the_other_vfo_to_transmit);
    RUN_TEST(test_split_does_nothing_on_a_memory_channel);
    RUN_TEST(test_choices_that_do_not_exist_yet_send_nothing);
    RUN_TEST(test_tuner_key_opens_its_choice);
    RUN_TEST(test_tuner_goes_in_and_out);
    RUN_TEST(test_tune_puts_the_tuner_in_and_shows_no_tuning_yet);
    RUN_TEST(test_tune_stops_while_tuning);
    RUN_TEST(test_tuner_is_in_when_it_is_in_the_transmit_path);
    RUN_TEST(test_a_choice_closes_when_its_reason_is_gone);
    RUN_TEST(test_a_value_that_is_not_known_is_only_asked_for);
    RUN_TEST(test_keys_that_need_the_mode_wait_for_it);
    RUN_TEST(test_everything_is_refused_when_locked_or_without_link);
    RUN_TEST(test_refused_on_air);
    RUN_TEST(test_only_tune_starts_the_tuner);
    RUN_TEST(test_refusals_have_a_text);
    return UNITY_END();
}

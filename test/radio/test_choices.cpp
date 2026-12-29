#include "choices.h"

#include <cstring>
#include <initializer_list>
#include <utility>

#include "unity.h"

using namespace radio;
using Kind = TouchResult::Kind;

namespace {

constexpr int kLsb = 1, kUsb = 2, kCw = 3, kFm = 4, kAm = 5, kFsk = 6, kCwR = 7, kFskR = 9;
constexpr int kModes[] = {kLsb, kUsb, kCw, kCwR, kFsk, kFskR, kAm, kFm};  // As they stand in the strip
constexpr Touch kKeys[] = {Touch::Mode, Touch::Agc,    Touch::NoiseReduction, Touch::NoiseBlanker,
                           Touch::Band, Touch::Filter, Touch::Notch,          Touch::Antenna,
                           Touch::Macros};

ChoiceState receiving(int cat_mode = kUsb) {
    return {.touch = {.link = true,
                      .cat_mode = cat_mode,
                      .values = {.processor = 0, .notch = 0, .noise_reduction = 0, .noise_blanker = 0, .data = 0,
                                 .filter = 1}},
            .vfo = {.a_hz = 14'195'000, .b_hz = 7'100'000, .split_known = true},
            .agc = 1,
            .f_keys = {.with_macro = 0b111111, .answers = FKeyCheck::Answers::All}};
}

struct Expected {
    const char *commands;
    bool closes;
};

// One for each option, in the order of the strip. There must not be more options
void expect_options(Touch key, const ChoiceState &state, std::initializer_list<Expected> all) {
    int option = 0;
    for (const Expected &expected : all) {
        const Pick result = pick(key, option++, state);
        TEST_ASSERT_EQUAL_STRING(expected.commands, result.commands.data());
        TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Send), static_cast<int>(result.kind));
        TEST_ASSERT_EQUAL_INT_MESSAGE(expected.closes, result.closes, expected.commands);
    }
    for (const int none : {-1, option}) {
        TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Nothing), static_cast<int>(pick(key, none, state).kind));
    }
}

void expect_refused(Kind kind, const char *message, const Pick &result) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(kind), static_cast<int>(result.kind));
    TEST_ASSERT_EQUAL_STRING(message, result.message);
    TEST_ASSERT_EQUAL_STRING("", result.commands.data());
    TEST_ASSERT_FALSE(result.closes);
}

void test_modes() {
    expect_options(Touch::Mode, receiving(),
                   {{"MD1;MD;", true}, {"MD2;MD;", true}, {"MD3;MD;", true}, {"MD7;MD;", true},
                    {"MD6;MD;", true}, {"MD9;MD;", true}, {"MD5;MD;", true}, {"MD4;MD;", true}});
    for (int i = 0; i < 8; i++) {
        TEST_ASSERT_EQUAL_INT(i, choice(Touch::Mode, receiving(kModes[i])).chosen);
        TEST_ASSERT_EQUAL_INT(kModes[i], pick(Touch::Mode, i, receiving()).cat_mode);
    }
    TEST_ASSERT_EQUAL_INT(-1, choice(Touch::Mode, receiving(0)).chosen);
}

void test_data_stands_beside_the_modes_that_have_it() {
    for (const int mode : {kLsb, kUsb, kAm, kFm}) {
        ChoiceState state = receiving(mode);
        state.touch.values.processor = 1;
        TEST_ASSERT_TRUE(choice(Touch::Mode, state).extra_on == false);
        Pick result = pick(Touch::Mode, kExtraOption, state);
        TEST_ASSERT_EQUAL_STRING("DA1;DA;PR;", result.commands.data());
        TEST_ASSERT_EQUAL_INT(1, result.values.data);
        TEST_ASSERT_EQUAL_INT(0, result.values.processor);
        TEST_ASSERT_FALSE(result.closes);

        state.touch.values = result.values;
        TEST_ASSERT_TRUE(choice(Touch::Mode, state).extra_on == true);
        TEST_ASSERT_EQUAL_STRING("DA0;DA;PR;", pick(Touch::Mode, kExtraOption, state).commands.data());
    }
    for (const int mode : {kCw, kCwR, kFsk, kFskR, 0}) {
        TEST_ASSERT_FALSE(choice(Touch::Mode, receiving(mode)).extra_on.has_value());
        expect_refused(Kind::Nothing, "", pick(Touch::Mode, kExtraOption, receiving(mode)));
    }
}

void test_agc() {
    ChoiceState state = receiving();
    expect_options(Touch::Agc, state, {{"GC1;GC;", true}, {"GC2;GC;", true}, {"GC0;GC;", true}});
    constexpr int kAnswers[] = {1, 2, 0};
    for (int i = 0; i < 3; i++) {
        state.agc = kAnswers[i];
        TEST_ASSERT_EQUAL_INT(i, choice(Touch::Agc, state).chosen);
        TEST_ASSERT_EQUAL_INT(kAnswers[i], pick(Touch::Agc, i, receiving()).agc);
    }
    for (const int unknown : {-1, 3}) {
        state.agc = unknown;
        TEST_ASSERT_EQUAL_INT(-1, choice(Touch::Agc, state).chosen);
    }
}

void test_not_offered_in_every_mode() {
    expect_refused(Kind::Nothing, "NOT IN FM", pick(Touch::Agc, 0, receiving(kFm)));
    expect_refused(Kind::Nothing, "NOT IN FM", pick(Touch::Notch, 2, receiving(kFm)));
    expect_refused(Kind::Nothing, "NOT IN AM", pick(Touch::Notch, 2, receiving(kAm)));
    for (const Touch key : kKeys) {
        for (const int mode : kModes) {
            const bool agc = key == Touch::Agc && mode == kFm;
            const bool notch = key == Touch::Notch && (mode == kFm || mode == kAm);
            TEST_ASSERT_EQUAL_INT(agc || notch, why_not_offered(key, mode) != nullptr);
        }
    }
}

// The strip stays open where MULTI turns a level
void test_noise_reduction() {
    ChoiceState state = receiving();
    expect_options(Touch::NoiseReduction, state,
                   {{"NR0;NR;", true}, {"NR1;NR;UIRL;", false}, {"NR2;NR;UIRS;", false}});
    constexpr const char *kLevels[] = {"", "UIRL;", "UIRS;"};
    for (int i = 0; i < 3; i++) {
        state.touch.values.noise_reduction = i;
        TEST_ASSERT_EQUAL_INT(i, choice(Touch::NoiseReduction, state).chosen);
        TEST_ASSERT_EQUAL_STRING(kLevels[i], choice(Touch::NoiseReduction, state).open_level);
        TEST_ASSERT_EQUAL_INT(i, pick(Touch::NoiseReduction, i, receiving()).values.noise_reduction);
    }
    state.touch.values.noise_reduction = -1;
    TEST_ASSERT_EQUAL_INT(-1, choice(Touch::NoiseReduction, state).chosen);
    TEST_ASSERT_EQUAL_STRING("", choice(Touch::NoiseReduction, state).open_level);
}

void test_noise_blanker() {
    ChoiceState state = receiving();
    expect_options(Touch::NoiseBlanker, state,
                   {{"NB0;NB;", true}, {"NB1;NB;UINL;", false}, {"NB2;NB;UINL;", false}, {"NB3;NB;UINL;", false}});
    for (int i = 0; i < 4; i++) {
        state.touch.values.noise_blanker = i;
        TEST_ASSERT_EQUAL_INT(i, choice(Touch::NoiseBlanker, state).chosen);
        TEST_ASSERT_EQUAL_STRING(i ? "UINL;" : "", choice(Touch::NoiseBlanker, state).open_level);
        TEST_ASSERT_EQUAL_INT(i, pick(Touch::NoiseBlanker, i, receiving()).values.noise_blanker);
    }
}

void test_notch() {
    ChoiceState state = receiving();
    expect_options(Touch::Notch, state,
                   {{"NT00;NT;", true}, {"NT10;NT;", true}, {"NT20;NT;BP;UINF;", false}, {"NT21;NT;BP;UINF;", false}});
    for (int i = 0; i < 4; i++) {
        state.touch.values.notch = i;
        TEST_ASSERT_EQUAL_INT(i, choice(Touch::Notch, state).chosen);
        TEST_ASSERT_EQUAL_STRING(i >= 2 ? "BP;UINF;" : "", choice(Touch::Notch, state).open_level);
        TEST_ASSERT_EQUAL_INT(i, pick(Touch::Notch, i, receiving()).values.notch);
    }
}

void test_no_auto_notch_in_cw() {
    for (const int mode : {kCw, kCwR}) {
        const Choice result = choice(Touch::Notch, receiving(mode));
        for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_INT(i != 1, result.available(i));
        expect_refused(Kind::Nothing, "NOT IN CW", pick(Touch::Notch, 1, receiving(mode)));
        TEST_ASSERT_EQUAL_STRING("NT20;NT;BP;UINF;", pick(Touch::Notch, 2, receiving(mode)).commands.data());
    }
    TEST_ASSERT_TRUE(choice(Touch::Notch, receiving(kFsk)).available(1));
}

void test_filter_asks_for_its_edges_and_stays_open() {
    for (const int mode : {kLsb, kUsb, kAm, kFm}) {
        expect_options(Touch::Filter, receiving(mode), {{"FL1;FL;SH;SL;", false}, {"FL2;FL;SH;SL;", false}});
    }
    for (const int mode : {kCw, kCwR}) {
        expect_options(Touch::Filter, receiving(mode), {{"FL1;FL;FW;IS;", false}, {"FL2;FL;FW;IS;", false}});
    }
    for (const int mode : {kFsk, kFskR}) {
        expect_options(Touch::Filter, receiving(mode), {{"FL1;FL;FW;", false}, {"FL2;FL;FW;", false}});
    }
    TEST_ASSERT_EQUAL_INT(0, choice(Touch::Filter, receiving()).chosen);
    TEST_ASSERT_EQUAL_INT(2, pick(Touch::Filter, 1, receiving()).values.filter);
}

void test_band() {
    TEST_ASSERT_EQUAL_INT(5, choice(Touch::Band, receiving()).chosen);
    TEST_ASSERT_EQUAL_STRING("BU02;MD;DA;FA;", pick(Touch::Band, 3, receiving()).commands.data());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Open),
                          static_cast<int>(pick(Touch::Band, kExtraOption, receiving()).kind));
    ChoiceState state = receiving();
    state.offset = {.kind = TransverterOffset::Kind::ByArci, .hz = 116'000'000};
    TEST_ASSERT_FALSE(choice(Touch::Band, state).available(0));
}

void test_on_the_air_mode_data_and_band_are_refused() {
    for (const bool tuning : {false, true}) {
        ChoiceState state = receiving();
        state.touch.transmitting = !tuning;
        state.touch.tuning = tuning;
        expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Mode, 0, state));
        expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Mode, kExtraOption, state));
        expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Band, 0, state));
        expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Band, kExtraOption, state));
        for (const Touch key : {Touch::Agc, Touch::NoiseReduction, Touch::NoiseBlanker, Touch::Filter, Touch::Notch}) {
            TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Send), static_cast<int>(pick(key, 0, state).kind));
        }
    }
}

void test_antenna() {
    ChoiceState state = receiving();
    state.touch.values.antenna = 1;
    TEST_ASSERT_EQUAL_INT(1, choice(Touch::Antenna, state).chosen);
    TEST_ASSERT_EQUAL_HEX32(0, choice(Touch::Antenna, state).unavailable);
    expect_options(Touch::Antenna, state, {{"AN199;AN;", true}, {"AN299;AN;", true}});

    state.antenna_server = {.in_use = true, .connected = true, .active = 3, .available = 0b111};
    TEST_ASSERT_EQUAL_INT(2, choice(Touch::Antenna, state).chosen);
    TEST_ASSERT_EQUAL_HEX32(0b11111000, choice(Touch::Antenna, state).unavailable);
    TEST_ASSERT_EQUAL_INT(1, pick(Touch::Antenna, 0, state).server_antenna);
    state.touch.transmitting = true;
    expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Antenna, 0, state));
    TEST_ASSERT_EQUAL_INT(0, pick(Touch::Antenna, 0, state).server_antenna);
}

void test_macros() {
    ChoiceState state = receiving();
    expect_options(Touch::Macros, state,
                   {{"MXE1;", true}, {"MXE2;", true}, {"MXE3;", true}, {"MXE4;", true}, {"MXE5;", true}, {"MXE6;", true}});
    TEST_ASSERT_EQUAL_INT(-1, choice(Touch::Macros, state).chosen);

    state.f_keys.with_macro = 0b100101;
    for (int key = 0; key < 6; key++) {
        const bool empty = key == 1 || key == 3 || key == 4;
        const Pick result = pick(Touch::Macros, key, state);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(empty ? Kind::Nothing : Kind::Send), static_cast<int>(result.kind));
        TEST_ASSERT_EQUAL(empty, result.commands[0] == 0);
        TEST_ASSERT_EQUAL(empty, !result.closes);
        TEST_ASSERT_EQUAL_STRING("", result.message);
    }

    // Not before ARCI has told what the keys run now
    TEST_ASSERT_EQUAL_UINT32(0, choice(Touch::Macros, state).unavailable);
    for (const auto [answers, message] : {std::pair(FKeyCheck::Answers::Waiting, ""), std::pair(FKeyCheck::Answers::Missing, "NO ANSWER")}) {
        state.f_keys.answers = answers;
        TEST_ASSERT_EQUAL_UINT32(0b111111, choice(Touch::Macros, state).unavailable);
        for (int key = 0; key < 6; key++) {
            const Pick result = pick(Touch::Macros, key, state);
            TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Nothing), static_cast<int>(result.kind));
            TEST_ASSERT_EQUAL_STRING("", result.commands.data());
            TEST_ASSERT_EQUAL_STRING(message, result.message);
            TEST_ASSERT_FALSE(result.closes);
        }
    }
    state.f_keys.answers = FKeyCheck::Answers::All;

    state.touch.transmitting = true;
    expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Macros, 0, state));
    state.touch.transmitting = false;
    state.touch.tuning = true;
    expect_refused(Kind::OnAir, "ON AIR", pick(Touch::Macros, 0, state));
}

void test_locked_without_arci_and_with_remote_lost_all_is_refused() {
    for (const Touch key : kKeys) {
        ChoiceState state = receiving();
        state.touch.locked = true;
        expect_refused(Kind::Locked, "LOCKED", pick(key, 0, state));
        state.touch.link = false;
        expect_refused(Kind::NoArci, "NO ARCI", pick(key, 0, state));
        state.touch.remote_lost = true;
        expect_refused(Kind::RemoteLost, "REMOTE LOST", pick(key, 0, state));
        state.touch.link = true;
        state.touch.locked = false;
        expect_refused(Kind::RemoteLost, "REMOTE LOST", pick(key, 0, state));
    }
}

// All that these units can send, in every mode, on both VFOs, on a channel and with a transverter
void test_nothing_here_transmits_or_is_cut() {
    int sent = 0;
    for (const Touch key : kKeys) {
        for (const int mode : kModes) {
            for (const Vfo vfo : {Vfo::A, Vfo::B, Vfo::Memory}) {
                for (const auto kind : {TransverterOffset::Kind::None, TransverterOffset::Kind::ByDisplay}) {
                    for (int option = 0; option <= kExtraOption; option++) {
                        ChoiceState state = receiving(mode);
                        state.vfo.receive = vfo;
                        state.offset = {.kind = kind, .minus = true, .hz = 1'000'000};
                        const Pick result = pick(key, option, state);
                        const char *text = result.commands.data();
                        const size_t length = std::strlen(text);
                        if (length == 0) continue;
                        sent++;
                        TEST_ASSERT_LESS_OR_EQUAL(61, length);  // uart_write_message() refuses more
                        TEST_ASSERT_EQUAL_CHAR(';', text[length - 1]);
                        for (const char *start = text; start < text + length; start = std::strchr(start, ';') + 1) {
                            for (const char *never : {"TX", "AC", "KY", "PB", "EX", "XO"}) {
                                TEST_ASSERT_NOT_EQUAL(0, std::strncmp(start, never, 2));
                            }
                            TEST_ASSERT_EQUAL(key == Touch::Antenna, std::strncmp(start, "AN", 2) == 0);
                        }
                    }
                }
            }
        }
    }
    TEST_ASSERT_GREATER_THAN(500, sent);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_modes);
    RUN_TEST(test_data_stands_beside_the_modes_that_have_it);
    RUN_TEST(test_agc);
    RUN_TEST(test_not_offered_in_every_mode);
    RUN_TEST(test_noise_reduction);
    RUN_TEST(test_noise_blanker);
    RUN_TEST(test_notch);
    RUN_TEST(test_no_auto_notch_in_cw);
    RUN_TEST(test_filter_asks_for_its_edges_and_stays_open);
    RUN_TEST(test_band);
    RUN_TEST(test_antenna);
    RUN_TEST(test_macros);
    RUN_TEST(test_on_the_air_mode_data_and_band_are_refused);
    RUN_TEST(test_locked_without_arci_and_with_remote_lost_all_is_refused);
    RUN_TEST(test_nothing_here_transmits_or_is_cut);
    return UNITY_END();
}

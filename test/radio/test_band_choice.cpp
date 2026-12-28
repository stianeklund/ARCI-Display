#include "band_choice.h"

#include "bands.h"
#include "unity.h"

using namespace radio;
using Kind = TouchResult::Kind;

namespace {

constexpr int kLsb = 1, kUsb = 2, kCw = 3;
enum Place { k160, k80, k60, k40, k30, k20, k17, k15, k12, k10, k6 };
constexpr TransverterOffset k2mByArci = {.kind = TransverterOffset::Kind::ByArci, .hz = 116'000'000};

ChoiceState on_20m() {
    return {.touch = {.link = true, .cat_mode = kUsb, .values = {.data = 0}},
            .vfo = {.a_hz = 14'195'000, .b_hz = 7'100'000, .memory_hz = 51'810'000, .split_known = true}};
}

FrequencyEntry typed(const char *keys) {
    FrequencyEntry entry;
    for (; *keys; keys++) entry.type(*keys);
    return entry;
}

void expect_sent(const char *commands, const Pick &pick) {
    TEST_ASSERT_EQUAL_STRING(commands, pick.commands.data());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Send), static_cast<int>(pick.kind));
    TEST_ASSERT_TRUE(pick.closes);
}

void expect_refused(const char *message, const Pick &pick) {
    TEST_ASSERT_EQUAL_STRING(message, pick.message);
    TEST_ASSERT_EQUAL_STRING("", pick.commands.data());
    TEST_ASSERT_FALSE(pick.closes);
}

void test_a_band_goes_to_where_the_radio_was_last() {
    const char *const commands[] = {"BU00;MD;DA;FA;", "BU01;MD;DA;FA;", nullptr, "BU02;MD;DA;FA;",
                                    "BU03;MD;DA;FA;", nullptr,          "BU05;MD;DA;FA;", "BU06;MD;DA;FA;",
                                    "BU07;MD;DA;FA;", "BU08;MD;DA;FA;", "BU09;MD;DA;FA;"};
    for (int i = 0; i < 11; i++) {
        if (!commands[i]) continue;
        const Pick pick = pick_band(i, on_20m());
        expect_sent(commands[i], pick);
        TEST_ASSERT_EQUAL_STRING(kBands[i].name, pick.message);
        TEST_ASSERT_EQUAL_INT(kUsb, pick.cat_mode);  // The radio tells the mode of the band
    }
    ChoiceState state = on_20m();
    state.vfo.a_hz = 7'100'000;
    expect_sent("BU04;MD;DA;FA;", pick_band(k20, state));
}

void test_the_band_in_use_only_closes() {
    const Pick pick = pick_band(k20, on_20m());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Nothing), static_cast<int>(pick.kind));
    TEST_ASSERT_EQUAL_STRING("", pick.commands.data());
    TEST_ASSERT_TRUE(pick.closes);
}

// Outside Europe these bands are wider, and the radio goes to its next place there too
void test_the_band_in_use_is_as_wide_as_in_the_radio() {
    const struct {
        uint32_t hz;
        int band;
    } kEdges[] = {{3'900'000, k80}, {4'000'000, k80}, {7'250'000, k40}, {7'300'000, k40}, {4'000'001, -1}, {7'300'001, -1}};
    for (const auto &[hz, band] : kEdges) {
        ChoiceState state = on_20m();
        state.vfo.a_hz = hz;
        TEST_ASSERT_EQUAL_INT(band, band_in_use(state));
        if (band >= 0) TEST_ASSERT_EQUAL_STRING("", pick_band(band, state).commands.data());
        state.vfo.receive = Vfo::Memory;
        if (band == k40) expect_sent("FR0;FR;FT;MD;DA;FA;", pick_band(k40, state));
    }
}

void test_60_m_is_a_frequency() {
    ChoiceState state = on_20m();
    expect_sent("FA00005355000;FA;", pick_band(k60, state));
    state.last_60m_hz = 5'371'500;
    expect_sent("FA00005371500;FA;", pick_band(k60, state));
    state.last_60m_hz = 7'100'000;  // Not in that band
    expect_sent("FA00005355000;FA;", pick_band(k60, state));
}

void test_60_m_has_the_upper_sideband() {
    ChoiceState state = on_20m();
    state.touch.cat_mode = kLsb;
    const Pick pick = pick_band(k60, state);
    expect_sent("FA00005355000;FA;MD2;MD;", pick);
    TEST_ASSERT_EQUAL_INT(kUsb, pick.cat_mode);
    state.touch.values.data = 1;
    expect_sent("FA00005355000;FA;", pick_band(k60, state));
    state.touch.values.data = 0;
    state.touch.cat_mode = kCw;
    expect_sent("FA00005355000;FA;", pick_band(k60, state));
}

void test_the_receive_vfo_moves() {
    ChoiceState state = on_20m();
    state.vfo.receive = Vfo::B;
    state.vfo.transmit = Vfo::B;
    TEST_ASSERT_EQUAL_INT(k40, band_in_use(state));
    expect_sent("BU04;MD;DA;FB;", pick_band(k20, state));
    expect_sent("FB00005355000;FB;", pick_band(k60, state));
    expect_sent("FB00014074000;FB;", set_frequency(typed("14.074"), state));

    state.vfo.transmit = Vfo::A;  // The same in split
    state.vfo.split = true;
    expect_sent("BU04;MD;DA;FB;", pick_band(k20, state));
    expect_sent("FB00014074000;FB;", set_frequency(typed("14.074"), state));
    state.vfo.receive = Vfo::A;
    state.vfo.transmit = Vfo::B;
    expect_sent("FA00014074000;FA;", set_frequency(typed("14.074"), state));
}

void test_tf_set_moves_the_transmit_vfo() {
    ChoiceState state = on_20m();
    state.vfo.transmit = Vfo::B;
    state.vfo.split = true;
    state.vfo.tf_set = true;
    TEST_ASSERT_EQUAL_INT(k40, band_in_use(state));
    expect_sent("FB00014074000;FB;", set_frequency(typed("14.074"), state));
    expect_sent("FB00021250000;FB;", pick_band(k15, state));
    state.vfo.split = false;  // Then it means nothing
    expect_sent("FA00014074000;FA;", set_frequency(typed("14.074"), state));
}

void test_a_memory_channel_is_left_for_vfo_a() {
    ChoiceState state = on_20m();
    state.vfo.receive = Vfo::Memory;
    state.vfo.transmit = Vfo::Memory;
    TEST_ASSERT_EQUAL_INT(k6, band_in_use(state));
    expect_sent("FR0;BU02;FR;FT;MD;DA;FA;", pick_band(k40, state));
    expect_sent("FR0;FR;FT;MD;DA;FA;", pick_band(k20, state));  // VFO A is there already
    expect_sent("FR0;FA00014074000;FR;FT;FA;", set_frequency(typed("14.074"), state));
    state.touch.cat_mode = kLsb;  // Of the channel, not of the VFO
    expect_sent("FR0;FA00005355000;FR;FT;FA;", pick_band(k60, state));
}

void test_bands_with_a_transverter() {
    ChoiceState state = on_20m();
    state.offset = k2mByArci;
    state.vfo.a_hz = 144'200'000;
    TEST_ASSERT_EQUAL_INT(-1, band_in_use(state));
    TEST_ASSERT_EQUAL_HEX32(0x7ff, bands_out_of_reach(state.offset));
    for (int i = 0; i < 11; i++) expect_refused("OUT OF RANGE", pick_band(i, state));

    // The radio on 28 MHz and up, the screen 28 MHz lower
    for (const auto kind : {TransverterOffset::Kind::ByArci, TransverterOffset::Kind::ByDisplay}) {
        const bool arci = kind == TransverterOffset::Kind::ByArci;
        state.offset = {.kind = kind, .minus = true, .hz = 28'000'000};
        state.vfo.a_hz = 7'100'000;
        TEST_ASSERT_EQUAL_INT(k40, band_in_use(state));
        TEST_ASSERT_EQUAL_HEX32(1u << k6, bands_out_of_reach(state.offset));
        expect_sent(arci ? "FA00014195000;FA;" : "FA00042195000;FA;", pick_band(k20, state));
        expect_sent(arci ? "FA00003700000;FA;MD1;MD;" : "FA00031700000;FA;MD1;MD;", pick_band(k80, state));
        expect_refused("OUT OF RANGE", pick_band(k6, state));
    }
    TEST_ASSERT_EQUAL_HEX32(0, bands_out_of_reach({}));
}

void test_a_typed_frequency_with_a_transverter() {
    ChoiceState state = on_20m();
    state.offset = k2mByArci;
    expect_sent("FA00144200000;FA;", set_frequency(typed("144.2"), state));
    expect_refused("OUT OF RANGE", set_frequency(typed("14.195"), state));
    state.offset.kind = TransverterOffset::Kind::ByDisplay;
    expect_sent("FA00028200000;FA;", set_frequency(typed("144.2"), state));
}

void expect_question(const char *commands, const Pick &pick) {
    TEST_ASSERT_EQUAL_STRING(commands, pick.commands.data());
    TEST_ASSERT_FALSE(pick.closes);
}

void test_what_is_not_known_is_asked_first() {
    ChoiceState state = on_20m();
    state.offset.kind = TransverterOffset::Kind::Unknown;
    expect_question("UIXD;EX0560000;XO;", pick_band(k40, state));
    expect_question("UIXD;EX0560000;XO;", set_frequency(typed("7.1"), state));
    TEST_ASSERT_EQUAL_HEX32(0, bands_out_of_reach(state.offset));
    state.vfo.split_known = false;
    expect_question("FR;FT;", pick_band(k40, state));
    expect_question("FR;FT;", set_frequency(typed("7.1"), state));
}

// Without it a band key can go to the next place of the band the radio is in already
void test_the_frequency_must_be_known_for_a_band() {
    ChoiceState state = on_20m();
    state.vfo.a_hz = 0;
    expect_question("FA;", pick_band(k40, state));
    state.vfo.receive = Vfo::Memory;  // It is left for VFO A
    expect_question("FA;", pick_band(k40, state));
    state.vfo.receive = Vfo::B;
    expect_sent("BU04;MD;DA;FB;", pick_band(k20, state));
    state.vfo.b_hz = 0;
    expect_question("FB;", pick_band(k40, state));
    expect_sent("FB00014074000;FB;", set_frequency(typed("14.074"), state));
}

void test_set_without_a_frequency() {
    const Pick empty = set_frequency({}, on_20m());
    TEST_ASSERT_TRUE(empty.closes);
    TEST_ASSERT_EQUAL_STRING("", empty.commands.data());
    TEST_ASSERT_EQUAL_STRING("", empty.message);
    expect_refused("OUT OF RANGE", set_frequency(typed("61"), on_20m()));
    expect_refused("OUT OF RANGE", set_frequency(typed("."), on_20m()));
}

void test_set_is_refused_like_the_other_keys() {
    ChoiceState state = on_20m();
    state.touch.transmitting = true;
    expect_refused("ON AIR", set_frequency(typed("7.1"), state));
    expect_refused("ON AIR", set_frequency({}, state));
    state.touch.transmitting = false;
    state.touch.locked = true;
    expect_refused("LOCKED", set_frequency(typed("7.1"), state));
    state.touch.link = false;
    expect_refused("NO ARCI", set_frequency(typed("7.1"), state));
    state.touch.remote_lost = true;
    expect_refused("REMOTE LOST", set_frequency(typed("7.1"), state));
}

void test_type_opens_the_keys() {
    const Pick pick = pick_band(kExtraOption, on_20m());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Open), static_cast<int>(pick.kind));
    TEST_ASSERT_EQUAL_STRING("", pick.commands.data());
    for (const int none : {-1, 11, 12, 14}) expect_refused("", pick_band(none, on_20m()));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_a_band_goes_to_where_the_radio_was_last);
    RUN_TEST(test_the_band_in_use_only_closes);
    RUN_TEST(test_the_band_in_use_is_as_wide_as_in_the_radio);
    RUN_TEST(test_60_m_is_a_frequency);
    RUN_TEST(test_60_m_has_the_upper_sideband);
    RUN_TEST(test_the_receive_vfo_moves);
    RUN_TEST(test_tf_set_moves_the_transmit_vfo);
    RUN_TEST(test_a_memory_channel_is_left_for_vfo_a);
    RUN_TEST(test_bands_with_a_transverter);
    RUN_TEST(test_a_typed_frequency_with_a_transverter);
    RUN_TEST(test_what_is_not_known_is_asked_first);
    RUN_TEST(test_the_frequency_must_be_known_for_a_band);
    RUN_TEST(test_set_without_a_frequency);
    RUN_TEST(test_set_is_refused_like_the_other_keys);
    RUN_TEST(test_type_opens_the_keys);
    return UNITY_END();
}

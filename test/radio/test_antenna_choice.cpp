#include "antenna_choice.h"

#include "unity.h"

using namespace radio;
using Kind = TouchResult::Kind;

namespace {

ChoiceState with_server(int active = 1) {
    return {.touch = {.link = true, .cat_mode = 2, .values = {.antenna = 0}},
            .antenna_server = {.in_use = true, .connected = true, .active = active, .available = 0b10001101}};
}

ChoiceState without_server(int connector = 0) {
    ChoiceState state = with_server();
    state.touch.values.antenna = connector;
    state.antenna_server.in_use = false;
    return state;
}

void expect_nothing_for_the_radio(const Pick &pick) {
    TEST_ASSERT_EQUAL_STRING("", pick.commands.data());
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Nothing), static_cast<int>(pick.kind));
}

void test_the_server_is_asked_for_an_antenna_it_has() {
    for (const int option : {2, 3, 7}) {
        const Pick pick = pick_antenna(option, with_server());
        expect_nothing_for_the_radio(pick);
        TEST_ASSERT_EQUAL_INT(option + 1, pick.server_antenna);
        TEST_ASSERT_TRUE(pick.closes);
        TEST_ASSERT_EQUAL_STRING("", pick.message);
        TEST_ASSERT_EQUAL_INT(0, pick.values.antenna);  // ANT 1 of the radio stays
    }
}

void test_the_antenna_in_use_only_closes() {
    const Pick pick = pick_antenna(0, with_server());
    expect_nothing_for_the_radio(pick);
    TEST_ASSERT_EQUAL_INT(0, pick.server_antenna);
    TEST_ASSERT_TRUE(pick.closes);
}

void test_an_antenna_that_is_not_available() {
    TEST_ASSERT_EQUAL_HEX32(0b01110010, antennas_not_available(with_server()));
    for (const int option : {1, 4, 5, 6}) {
        const Pick pick = pick_antenna(option, with_server());
        expect_nothing_for_the_radio(pick);
        TEST_ASSERT_EQUAL_INT(0, pick.server_antenna);
        TEST_ASSERT_EQUAL_STRING("NOT AVAILABLE", pick.message);
        TEST_ASSERT_FALSE(pick.closes);
    }
}

void test_a_server_that_does_not_answer() {
    ChoiceState state = with_server();
    state.antenna_server.connected = false;
    TEST_ASSERT_EQUAL_HEX32(0xFF, antennas_not_available(state));
    TEST_ASSERT_EQUAL_INT(-1, antenna_in_use(state));
    for (int option = 0; option < kServerAntennas; option++) {
        const Pick pick = pick_antenna(option, state);
        expect_nothing_for_the_radio(pick);
        TEST_ASSERT_EQUAL_INT(0, pick.server_antenna);
        TEST_ASSERT_EQUAL_STRING("NO LINK", pick.message);
        TEST_ASSERT_FALSE(pick.closes);
    }
}

void test_which_antenna_is_in_use() {
    for (int active = 1; active <= kServerAntennas; active++) TEST_ASSERT_EQUAL_INT(active - 1, antenna_in_use(with_server(active)));
    TEST_ASSERT_EQUAL_INT(-1, antenna_in_use(with_server(0)));
    for (const int connector : {-1, 0, 1}) TEST_ASSERT_EQUAL_INT(connector, antenna_in_use(without_server(connector)));
}

void test_without_the_server_the_radio_chooses() {
    TEST_ASSERT_EQUAL_HEX32(0, antennas_not_available(without_server()));
    constexpr const char *kCommands[] = {"AN099;AN;", "AN199;AN;"};
    for (const int option : {0, 1}) {
        for (const int connector : {-1, 0, 1}) {
            const Pick pick = pick_antenna(option, without_server(connector));
            TEST_ASSERT_EQUAL_STRING(kCommands[option], pick.commands.data());
            TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Send), static_cast<int>(pick.kind));
            TEST_ASSERT_EQUAL_INT(option, pick.values.antenna);
            TEST_ASSERT_EQUAL_INT(0, pick.server_antenna);
            TEST_ASSERT_TRUE(pick.closes);
        }
    }
}

void test_options_that_do_not_exist() {
    for (const ChoiceState &state : {with_server(), without_server()}) {
        for (const int option : {-1, state.antenna_server.in_use ? 8 : 2, kExtraOption}) {
            const Pick pick = pick_antenna(option, state);
            expect_nothing_for_the_radio(pick);
            TEST_ASSERT_EQUAL_INT(0, pick.server_antenna);
            TEST_ASSERT_FALSE(pick.closes);
        }
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_the_server_is_asked_for_an_antenna_it_has);
    RUN_TEST(test_the_antenna_in_use_only_closes);
    RUN_TEST(test_an_antenna_that_is_not_available);
    RUN_TEST(test_a_server_that_does_not_answer);
    RUN_TEST(test_which_antenna_is_in_use);
    RUN_TEST(test_without_the_server_the_radio_chooses);
    RUN_TEST(test_options_that_do_not_exist);
    return UNITY_END();
}

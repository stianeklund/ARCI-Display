#include "mode_queries.h"

#include <string>

#include "unity.h"

using radio::ModeQueries;

namespace {

constexpr int kLsb = 1, kUsb = 2, kCw = 3, kFm = 4, kAm = 5, kFsk = 6, kCwReverse = 7, kFskReverse = 9;

std::string ask(ModeQueries &queries, int mode, bool data = false) {
    std::string all;
    for (const char *command : queries.update(mode, data)) all += command;
    return all;
}

void expect(const char *commands, const std::string &asked) { TEST_ASSERT_EQUAL_STRING(commands, asked.c_str()); }

void test_first_mode_asks_for_its_filter_and_vox() {
    for (int mode : {kLsb, kUsb, kFm, kAm}) {
        ModeQueries queries;
        expect("SH;SL;DA;VX;", ask(queries, mode));
    }
    for (int mode : {kCw, kCwReverse}) {
        ModeQueries queries;
        expect("FW;IS;VX;", ask(queries, mode));
    }
    for (int mode : {kFsk, kFskReverse}) {
        ModeQueries queries;
        expect("FW;VX;", ask(queries, mode));
    }
}

void test_nothing_is_asked_when_nothing_changed() {
    ModeQueries queries;
    ask(queries, kUsb);
    expect("", ask(queries, kUsb));
    ask(queries, kUsb, true);
    expect("", ask(queries, kUsb, true));
}

void test_vox_is_asked_only_between_cw_and_the_other_modes() {
    ModeQueries queries;
    ask(queries, kUsb);
    expect("SH;SL;DA;", ask(queries, kLsb));
    expect("FW;IS;VX;", ask(queries, kCw));
    expect("FW;IS;", ask(queries, kCwReverse));
    expect("FW;VX;", ask(queries, kFsk));
    expect("SH;SL;DA;", ask(queries, kUsb));
    expect("FW;", ask(queries, kFsk));
}

void test_data_on_and_off_asks_for_the_filter_again() {
    ModeQueries queries;
    for (int mode : {kLsb, kUsb, kFm, kAm}) {
        ask(queries, mode);
        expect("SH;SL;", ask(queries, mode, true));
        expect("SH;SL;", ask(queries, mode, false));
    }
}

void test_mode_and_data_changing_together_ask_once() {
    ModeQueries queries;
    ask(queries, kUsb);
    expect("SH;SL;DA;", ask(queries, kLsb, true));
    expect("", ask(queries, kLsb, true));
}

void test_data_means_nothing_in_cw_and_fsk() {
    ModeQueries queries;
    for (int mode : {kCw, kCwReverse, kFsk, kFskReverse}) {
        ask(queries, mode);
        expect("", ask(queries, mode, true));
        expect("", ask(queries, mode, false));
    }
}

void test_unknown_mode_is_ignored() {
    ModeQueries queries;
    ask(queries, kUsb);
    for (int mode : {-1, 0, 8, 10, 12}) expect("", ask(queries, mode, true));
    expect("", ask(queries, kUsb));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_first_mode_asks_for_its_filter_and_vox);
    RUN_TEST(test_nothing_is_asked_when_nothing_changed);
    RUN_TEST(test_vox_is_asked_only_between_cw_and_the_other_modes);
    RUN_TEST(test_data_on_and_off_asks_for_the_filter_again);
    RUN_TEST(test_mode_and_data_changing_together_ask_once);
    RUN_TEST(test_data_means_nothing_in_cw_and_fsk);
    RUN_TEST(test_unknown_mode_is_ignored);
    return UNITY_END();
}

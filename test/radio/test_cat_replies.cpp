#include "cat_replies.h"

#include <string>

#include "unity.h"

using namespace radio;

namespace {

constexpr size_t kLongest = 63;  // What the receive buffer holds today

MacroReply parse(const std::string &text) {
    return parse_macro_reply(text, kLongest);
}

void expect_not_valid(const std::string &text) {
    TEST_ASSERT_TRUE_MESSAGE(parse(text).kind == MacroReplyKind::NotValid, text.c_str());
}

void test_reads_a_macro() {
    for (const char *text : {"MXR07,20M FT8,FA00014074000|MD2|DA1", "MXR07,20M FT8,FA00014074000|MD2|DA1;"}) {
        const MacroReply reply = parse(text);
        TEST_ASSERT_TRUE(reply.kind == MacroReplyKind::Macro);
        TEST_ASSERT_EQUAL_INT(7, reply.macro.id);
        TEST_ASSERT_EQUAL_STRING("20M FT8", reply.macro.name);
        TEST_ASSERT_EQUAL_STRING("FA00014074000|MD2|DA1", reply.macro.command);
    }
}

void test_a_comma_in_the_command_belongs_to_the_command() {
    TEST_ASSERT_EQUAL_STRING("KY CQ, CQ", parse("MXR04,CQ,KY CQ, CQ").macro.command);
}

void test_an_empty_place_is_a_macro_without_texts() {
    const MacroReply reply = parse("MXR50,,;");
    TEST_ASSERT_TRUE(reply.kind == MacroReplyKind::Macro);
    TEST_ASSERT_EQUAL_INT(50, reply.macro.id);
    TEST_ASSERT_EQUAL_STRING("", reply.macro.name);
    TEST_ASSERT_EQUAL_STRING("", reply.macro.command);
}

void test_refuses_bad_macros() {
    for (const char *text : {"", ";", "MX", "MXR", "MXR;", "MXR07", "MXR07;", "MXR07,20M FT8", "MXR00,A,MD2", "MXR51,A,MD2",
                             "MXR7,A,MD2", "MXRx7,A,MD2", "MXR071,A,MD2", "MXR07,A,MD2;DA1;", "MXW07", "MXE1", "FA00014074000"}) {
        expect_not_valid(text);
    }
}

void test_refuses_texts_longer_than_arci_can_keep() {
    const std::string name(31, 'N');
    const std::string command(63, 'C');
    const MacroReply longest = parse("MXR01," + name + "," + command + ";");
    TEST_ASSERT_TRUE(longest.kind == MacroReplyKind::Macro);
    TEST_ASSERT_EQUAL_STRING(name.c_str(), longest.macro.name);
    TEST_ASSERT_EQUAL_STRING(command.c_str(), longest.macro.command);

    expect_not_valid("MXR01,N" + name + ",MD2;");
    expect_not_valid("MXR01,A,C" + command + ";");
}

// uart.cpp hands over what it has when its buffer is full. The end of the macro is then missing
void test_refuses_a_macro_cut_short_by_a_full_buffer() {
    const std::string start = "MXR01,A,";
    const std::string fits = start + std::string(kLongest - start.size() - 1, 'C');
    TEST_ASSERT_TRUE(parse(fits).kind == MacroReplyKind::Macro);
    expect_not_valid(fits + "C");
    TEST_ASSERT_TRUE_MESSAGE(parse(fits + "C;").kind == MacroReplyKind::Macro, "The end was seen, so nothing is missing");
}

void test_reads_all_twelve_places() {
    for (const char *text : {"MXA01,02,03,00,05,00,07,08,00,10,11,50", "MXA01,02,03,00,05,00,07,08,00,10,11,50;"}) {
        const MacroReply reply = parse(text);
        TEST_ASSERT_TRUE(reply.kind == MacroReplyKind::AllPlaces);
        const KeyPlaces expected = {1, 2, 3, 0, 5, 0, 7, 8, 0, 10, 11, 50};
        TEST_ASSERT_EQUAL_UINT8_ARRAY(expected.data(), reply.places.data(), expected.size());
    }
}

// These were read as the start of a list, so they changed F1 and F2
void test_reads_the_answer_for_a_hold_place() {
    struct Case {
        const char *text;
        int place;
        int id;
    };
    for (const Case &c : {Case{"MXA3,05;", 3, 5}, Case{"MXA7,05;", 7, 5}, Case{"MXA9,00", 9, 0}, Case{"MXA10,05;", 10, 5},
                          Case{"MXA12,50", 12, 50}}) {
        const MacroReply reply = parse(c.text);
        TEST_ASSERT_TRUE_MESSAGE(reply.kind == MacroReplyKind::OnePlace, c.text);
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.place, reply.place, c.text);
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.id, reply.macro.id, c.text);
    }
}

void test_refuses_bad_places() {
    for (const char *text : {"MXA", "MXA;", "MXA0,05", "MXA13,05", "MXA01,02", "MXA7,5", "MXA7,51", "MXA7,", "MXA10;", "MXA7,05,", "MXA10,055", "MXA10,05,",
                             "MXA7.05", "MXAx,05",
                             "MXA01,02,03,04,05,06",                      // Half a list
                             "MXA01,02,03,00,05,00,07,08,00,10,11",       // One missing
                             "MXA01,02,03,00,05,00,07,08,00,10,11,51",    // No such macro
                             "MXA01,02,03,00,05,00,07,08,00,10,11,12,13",
                             "MXA01,02,03,00,05,00,07,08,00,10,11.12",
                             "MXA01,02,03,00,05,00,07,08,00,10,11,1x"}) {
        expect_not_valid(text);
    }
}

void test_a_refused_answer_carries_nothing() {
    const MacroReply list = parse("MXA01,02,03,00,05,00,07,08,00,10,11,51");
    for (const uint8_t id : list.places) TEST_ASSERT_EQUAL_INT(0, id);

    const MacroReply macro = parse("MXR07,NAME," + std::string(64, 'C') + ";");
    TEST_ASSERT_EQUAL_INT(0, macro.macro.id);
    TEST_ASSERT_EQUAL_STRING("", macro.macro.name);
}

// The menu shows 1 to 3, the radio counts 0 to 2
void test_fm_mic_gain_is_shown_one_higher_than_the_radio_counts() {
    TEST_ASSERT_EQUAL_INT(1, parse_fm_mic_gain("EX05300000").value_or(-1));
    TEST_ASSERT_EQUAL_INT(2, parse_fm_mic_gain("EX05300001;").value_or(-1));
    TEST_ASSERT_EQUAL_INT(3, parse_fm_mic_gain("EX0530000002;").value_or(-1));
    for (int shown = 1; shown <= 3; ++shown) {
        const std::string answer = "EX0530000" + std::to_string(fm_mic_gain_for_radio(shown));
        TEST_ASSERT_EQUAL_INT(shown, parse_fm_mic_gain(answer).value_or(-1));
    }
}

void test_refuses_bad_fm_mic_gain() {
    for (const char *text : {"", "EX", "EX0530000", "EX0530000;", "EX05300003", "EX0530000-1", "EX05300001x", "EX05300001;;",
                             "EX05400001", "EX05310001", "EX053000000000000001"}) {
        TEST_ASSERT_FALSE_MESSAGE(parse_fm_mic_gain(text).has_value(), text);
    }
}

// ARCI passes changes that a PC program makes on to the display
void test_reads_changes_made_on_the_pc() {
    const MacroReply written = parse("MXW07,CQ,KY CQ|MD3;");
    TEST_ASSERT_TRUE(written.kind == MacroReplyKind::Macro);
    TEST_ASSERT_EQUAL_INT(7, written.macro.id);
    TEST_ASSERT_EQUAL_STRING("KY CQ|MD3", written.macro.command);

    const MacroReply deleted = parse("MXD07;");
    TEST_ASSERT_TRUE(deleted.kind == MacroReplyKind::Deleted);
    TEST_ASSERT_EQUAL_INT(7, deleted.macro.id);
    for (const char *text : {"MXD", "MXD0", "MXD00", "MXD51", "MXD071"}) expect_not_valid(text);
}

void expect_switch(std::optional<bool> (*parse_text)(std::string_view), std::string_view off, std::string_view on) {
    for (const std::string end : {"", ";"}) {
        const std::optional<bool> is_off = parse_text(std::string(off) + end);
        const std::optional<bool> is_on = parse_text(std::string(on) + end);
        TEST_ASSERT_TRUE(is_off.has_value() && !*is_off);
        TEST_ASSERT_TRUE(is_on.has_value() && *is_on);
    }
}

void test_reads_lock_fine_step_and_transverter() {
    expect_switch(radio::parse_lock, "LK00", "LK10");
    expect_switch(radio::parse_fine_step, "FS0", "FS1");
    expect_switch(radio::parse_transverter_enabled, "UIXD0", "UIXD1");
}

void test_refuses_bad_lock() {
    for (const char *text : {"", ";", "0", "LK", "LK;", "LK0", "LK1", "LK11", "LK20", "LK100", "LK10;;", "LK10x", "FS10"}) {
        TEST_ASSERT_FALSE_MESSAGE(radio::parse_lock(text).has_value(), text);
    }
}

// The question itself says nothing about the state
void test_refuses_bad_fine_step_and_transverter() {
    for (const char *text : {"", "FS", "FS;", "FS2", "FS01", "FS10", "FS1;;", "UIXD", "UIXD;", "UIXD2", "UIXD-1", "UIXD10"}) {
        TEST_ASSERT_FALSE_MESSAGE(radio::parse_fine_step(text).has_value(), text);
        TEST_ASSERT_FALSE_MESSAGE(radio::parse_transverter_enabled(text).has_value(), text);
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_a_macro);
    RUN_TEST(test_a_comma_in_the_command_belongs_to_the_command);
    RUN_TEST(test_an_empty_place_is_a_macro_without_texts);
    RUN_TEST(test_refuses_bad_macros);
    RUN_TEST(test_refuses_texts_longer_than_arci_can_keep);
    RUN_TEST(test_refuses_a_macro_cut_short_by_a_full_buffer);
    RUN_TEST(test_reads_all_twelve_places);
    RUN_TEST(test_reads_the_answer_for_a_hold_place);
    RUN_TEST(test_refuses_bad_places);
    RUN_TEST(test_a_refused_answer_carries_nothing);
    RUN_TEST(test_fm_mic_gain_is_shown_one_higher_than_the_radio_counts);
    RUN_TEST(test_refuses_bad_fm_mic_gain);
    RUN_TEST(test_reads_changes_made_on_the_pc);
    RUN_TEST(test_reads_lock_fine_step_and_transverter);
    RUN_TEST(test_refuses_bad_lock);
    RUN_TEST(test_refuses_bad_fine_step_and_transverter);
    return UNITY_END();
}

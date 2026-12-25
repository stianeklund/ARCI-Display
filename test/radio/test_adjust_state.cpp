#include "adjust_state.h"
#include "unity.h"

namespace {

using radio::AdjustState;
using radio::ConsoleMessage;
using radio::Control;
using radio::parse_console_message;
using Kind = radio::ConsoleMessage::Kind;

void console(AdjustState &state, const char *text, uint32_t now_ms) {
    state.console(parse_console_message(text), now_ms);
}

void expect_shown(const AdjustState &state, Control control, int value) {
    const auto shown = state.shown();
    TEST_ASSERT_TRUE_MESSAGE(shown.has_value(), "nothing is shown");
    TEST_ASSERT_EQUAL_INT(static_cast<int>(control), static_cast<int>(shown->control));
    TEST_ASSERT_EQUAL_INT(value, shown->value);
}

void expect_nothing(const AdjustState &state) {
    TEST_ASSERT_FALSE(state.shown().has_value());
}

// As ARCI writes them: PanelUiController::popupFrame and UICommandHandler::format...
void test_reads_every_value_of_the_console() {
    struct Case {
        const char *text;
        Control control;
        int value;
        int min, max;
    };
    for (const Case &c : {Case{"UIPC050;", Control::Power, 50, 5, 100}, Case{"UIML010;", Control::TxMonitor, 10, 0, 20},
                          Case{"UICG045;", Control::CwCarrier, 45, 0, 100}, Case{"UIKS020;", Control::KeyingSpeed, 20, 4, 60},
                          Case{"UIRL005;", Control::Nr1Level, 5, 1, 10}, Case{"UIRS000;", Control::Nr2Speed, 0, 0, 9},
                          Case{"UINL010;", Control::NbLevel, 10, 1, 10}, Case{"UIPI100;", Control::ProcInput, 100, 0, 100},
                          Case{"UIPO000;", Control::ProcOutput, 0, 0, 100}, Case{"UINF127;", Control::Notch, 127, 0, 127},
                          Case{"UIIS0650;", Control::IfShift, 650, 300, 1000}, Case{"UIRI+0120;", Control::RitXitOffset, 120, -9999, 9999},
                          Case{"UIRI-9999;", Control::RitXitOffset, -9999, -9999, 9999}, Case{"UIRI+0000;", Control::RitXitOffset, 0, -9999, 9999},
                          Case{"UIDA1;", Control::DataMode, 1, 0, 1}, Case{"UIPC050", Control::Power, 50, 5, 100}}) {
        const ConsoleMessage message = parse_console_message(c.text);
        TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(Kind::Value), static_cast<int>(message.kind), c.text);
        TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(c.control), static_cast<int>(message.control), c.text);
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.value, message.value, c.text);
        AdjustState state;
        state.console(message, 0);
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.min, state.shown()->min, c.text);
        TEST_ASSERT_EQUAL_INT_MESSAGE(c.max, state.shown()->max, c.text);
    }
}

void test_reads_the_close() {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Close), static_cast<int>(parse_console_message("UIMN0;").kind));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(Kind::Close), static_cast<int>(parse_console_message("UIMN0").kind));
}

void test_other_and_damaged_text_is_no_message() {
    for (const char *text : {"", ";", "UI", "UI;", "UIPC", "UIPC;", "UIPC05;", "UIPC0050;", "UIPC05A;", "UIPC-05;",
                             "UIPC050;;", "UIPC050UIMN0;", "UIPC000;", "UIPC101;", "UINL000;", "UIKS003;", "UIDA2;",
                             "UIIS0299;", "UIRI0120;", "UIRI+012;", "UIRI+;", "UIRI", "UIMN;", "UIMN1;", "UIMN00;",
                             "UIBL128;", "UIXD1;", "UIDE1;", "UI  ;", "PC050;", "XXPC050;"}) {
        TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(Kind::None),
                                      static_cast<int>(parse_console_message(text).kind), text);
    }
}

void test_console_opens_turns_and_closes() {
    AdjustState state;
    expect_nothing(state);
    console(state, "UIPC050;", 0);
    expect_shown(state, Control::Power, 50);
    TEST_ASSERT_TRUE(state.shown()->by_console);
    console(state, "UIPC055;", 100);
    expect_shown(state, Control::Power, 55);
    console(state, "UIMN0;", 200);
    expect_nothing(state);
}

void test_console_changes_control_without_closing_first() {
    AdjustState state;
    console(state, "UIPI050;", 0);
    console(state, "UIPO060;", 100);
    expect_shown(state, Control::ProcOutput, 60);
}

void test_console_opens_again_right_after_its_close() {
    AdjustState state;
    console(state, "UIPC050;", 0);
    console(state, "UIMN0;", 100);
    console(state, "UIPC050;", 100);
    expect_shown(state, Control::Power, 50);
}

void test_damaged_text_changes_nothing() {
    AdjustState state;
    console(state, "UIPC050;", 0);
    console(state, "UIPC0", 10);
    console(state, "UIMN", 20);
    expect_shown(state, Control::Power, 50);
}

void test_late_value_does_not_undo_a_close_on_the_display() {
    AdjustState state;
    console(state, "UICG045;", 0);
    TEST_ASSERT_TRUE(state.close(100));
    expect_nothing(state);
    console(state, "UICG046;", 120);  // Was on its way when the display closed it
    expect_nothing(state);
    console(state, "UIMN0;", 140);    // ARCI's answer to the close
    console(state, "UICG046;", 150);  // The operator opens it again
    expect_shown(state, Control::CwCarrier, 46);
}

void test_console_can_open_another_control_after_a_close_on_the_display() {
    AdjustState state;
    console(state, "UICG045;", 0);
    state.close(100);
    console(state, "UIPC050;", 120);
    expect_shown(state, Control::Power, 50);
}

void test_control_opens_again_when_the_answer_to_a_close_never_comes() {
    AdjustState state;
    console(state, "UICG045;", 0);
    state.close(100);
    console(state, "UICG046;", 100 + 1000);
    expect_nothing(state);
    console(state, "UICG047;", 100 + 1001);
    expect_shown(state, Control::CwCarrier, 47);
}

void test_nothing_to_close() {
    AdjustState state;
    TEST_ASSERT_FALSE(state.close(0));
    state.af_gain(10, 0);
    state.af_gain(20, 0);
    TEST_ASSERT_FALSE_MESSAGE(state.close(10), "ARCI knows nothing about a gain");
}

// ARCI closes 5 s after the last turn. Its message can be damaged, or dropped with updates off (UIDE0)
void test_lost_close_does_not_leave_the_value_on_the_screen() {
    AdjustState state;
    console(state, "UIPC050;", 0);
    console(state, "UIPC055;", 4000);
    state.tick(4000 + 5900);
    expect_shown(state, Control::Power, 55);
    state.tick(4000 + 6001);
    expect_nothing(state);
}

void test_gain_shows_when_it_changes_and_closes_by_itself() {
    AdjustState state;
    state.af_gain(100, 0);
    expect_nothing(state);  // The first answer is not a turn
    state.af_gain(105, 1000);
    expect_shown(state, Control::AfGain, 105);
    TEST_ASSERT_FALSE(state.shown()->by_console);
    state.af_gain(110, 2500);
    state.tick(4500);
    expect_shown(state, Control::AfGain, 110);
    state.tick(4501);
    expect_nothing(state);
}

void test_reading_the_same_gain_again_shows_nothing() {
    AdjustState state;
    state.rf_gain(255, 0);
    state.rf_gain(255, 300000);
    expect_nothing(state);
    state.rf_gain(250, 301000);
    state.rf_gain(250, 302500);
    state.tick(303001);
    expect_nothing(state);
}

void test_af_and_rf_are_separate() {
    AdjustState state;
    state.af_gain(100, 0);
    state.rf_gain(200, 0);
    expect_nothing(state);
    state.rf_gain(190, 10);
    expect_shown(state, Control::RfGain, 190);
    state.af_gain(90, 20);
    expect_shown(state, Control::AfGain, 90);
}

void test_gain_out_of_range_is_ignored() {
    AdjustState state;
    state.af_gain(100, 0);
    state.af_gain(-1, 1);
    state.af_gain(256, 2);
    state.af_gain(100, 3);
    expect_nothing(state);
}

void test_gain_covers_the_console_value_for_a_moment() {
    AdjustState state;
    state.af_gain(100, 0);
    console(state, "UIPC050;", 1000);
    state.af_gain(105, 1500);
    expect_shown(state, Control::AfGain, 105);
    TEST_ASSERT_FALSE(state.shown()->by_console);
    state.tick(3501);
    expect_shown(state, Control::Power, 50);  // MULTI still turns it
}

void test_the_last_knob_turned_is_shown() {
    AdjustState state;
    state.af_gain(100, 0);
    state.af_gain(105, 100);
    console(state, "UIPC050;", 200);
    expect_shown(state, Control::Power, 50);
    console(state, "UIMN0;", 300);
    expect_nothing(state);
}

void test_close_from_the_console_leaves_the_gain() {
    AdjustState state;
    state.af_gain(100, 0);
    console(state, "UIPC050;", 100);
    state.af_gain(105, 200);
    console(state, "UIMN0;", 300);
    expect_shown(state, Control::AfGain, 105);
    state.tick(2201);
    expect_nothing(state);
}

void test_position_in_the_range() {
    AdjustState state;
    console(state, "UIPC005;", 0);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, state.shown()->fraction());
    console(state, "UIPC100;", 0);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, state.shown()->fraction());
    console(state, "UIRI+0000;", 0);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, state.shown()->fraction());
    console(state, "UIIS0650;", 0);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, state.shown()->fraction());
    TEST_ASSERT_EQUAL_INT(300, state.shown()->min);
    TEST_ASSERT_EQUAL_INT(1000, state.shown()->max);
}

void test_clock_wrap() {
    constexpr uint32_t kStart = UINT32_MAX - 500;
    AdjustState state;
    state.af_gain(100, kStart);
    console(state, "UIPC050;", kStart);
    state.af_gain(105, kStart);
    state.tick(kStart + 400);
    expect_shown(state, Control::AfGain, 105);
    state.tick(1000);
    expect_shown(state, Control::AfGain, 105);
    state.tick(kStart + 2001);
    expect_shown(state, Control::Power, 50);
    state.close(kStart + 2100);
    console(state, "UIPC055;", kStart + 2200);
    expect_nothing(state);
    console(state, "UIMN0;", kStart);
    console(state, "UIPC050;", kStart);
    state.tick(kStart + 400);
    expect_shown(state, Control::Power, 50);
    state.close(kStart + 410);
    console(state, "UIPC055;", kStart + 420);
    expect_nothing(state);
}

// Fault: when ARCI's answer to a close was lost, the value it opened again stayed hidden
void test_value_opened_again_shows_when_the_answer_to_a_close_was_lost() {
    AdjustState state;
    console(state, "UICG045;", 0);
    state.close(100);
    console(state, "UICG046;", 400);
    expect_nothing(state);
    state.tick(1101);
    expect_shown(state, Control::CwCarrier, 46);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_reads_every_value_of_the_console);
    RUN_TEST(test_reads_the_close);
    RUN_TEST(test_other_and_damaged_text_is_no_message);
    RUN_TEST(test_console_opens_turns_and_closes);
    RUN_TEST(test_console_changes_control_without_closing_first);
    RUN_TEST(test_console_opens_again_right_after_its_close);
    RUN_TEST(test_damaged_text_changes_nothing);
    RUN_TEST(test_late_value_does_not_undo_a_close_on_the_display);
    RUN_TEST(test_console_can_open_another_control_after_a_close_on_the_display);
    RUN_TEST(test_control_opens_again_when_the_answer_to_a_close_never_comes);
    RUN_TEST(test_nothing_to_close);
    RUN_TEST(test_lost_close_does_not_leave_the_value_on_the_screen);
    RUN_TEST(test_gain_shows_when_it_changes_and_closes_by_itself);
    RUN_TEST(test_reading_the_same_gain_again_shows_nothing);
    RUN_TEST(test_af_and_rf_are_separate);
    RUN_TEST(test_gain_out_of_range_is_ignored);
    RUN_TEST(test_gain_covers_the_console_value_for_a_moment);
    RUN_TEST(test_the_last_knob_turned_is_shown);
    RUN_TEST(test_close_from_the_console_leaves_the_gain);
    RUN_TEST(test_position_in_the_range);
    RUN_TEST(test_clock_wrap);
    RUN_TEST(test_value_opened_again_shows_when_the_answer_to_a_close_was_lost);
    return UNITY_END();
}

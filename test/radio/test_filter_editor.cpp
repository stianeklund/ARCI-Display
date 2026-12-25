#include "filter_editor.h"

#include <string>
#include <tuple>
#include <utility>

#include "unity.h"

using namespace radio;

namespace {

using Control = FilterControl;

std::string s_sent;  // Everything since the last look
bool s_queue_full = false;
int s_tries = 0;

bool send(const char *message) {
    s_tries++;
    if (s_queue_full) return false;
    s_sent += message;
    return true;
}

// 200 to 2800 Hz with the notch at 1150 Hz
constexpr FilterReadings kSsb = {.cat_mode = 2, .filter = 1, .sh = 9, .sl = 3, .fw_hz = 0, .pitch_hz = 700, .shift_hz = 700,
                                 .notch = 2, .notch_position = 40};
constexpr FilterReadings kCw = {.cat_mode = 3, .filter = 1, .sh = 9, .sl = 3, .fw_hz = 500, .pitch_hz = 700, .shift_hz = 700,
                                .notch = 2, .notch_position = 40};

struct Bench {
    FilterEditor editor;
    uint32_t now = 1000;

    explicit Bench(const FilterReadings &readings) { editor.set_radio(readings); }

    // What was sent in this time
    std::string run(uint32_t ms) {
        for (const uint32_t end = now + ms; now < end; now += 20) editor.tick(now, send);
        return std::exchange(s_sent, {});
    }
};

constexpr float kPerHz = 0.2f;  // As a ruler to 3600 Hz

// A finger takes the control and goes on until the value is there
void drag(FilterEditor &editor, Control control, int hz) {
    editor.hold(control);
    const int way = hz > hz_of(editor.shown(), control) ? 1 : -1;
    for (int distance = 0; distance < 1000 && (hz - hz_of(editor.shown(), control)) * way > 0; distance++) {
        editor.pull(distance * way, kPerHz);
    }
}

int low(const FilterEditor &editor) { return filter_view(editor.shown()).low_hz; }

void test_each_control_sends_and_asks() {
    const struct {
        FilterReadings from;
        Control control;
        int hz;
        const char *set, *asked;
    } kCases[] = {
        {kSsb, Control::LowCut, 300, "SL04;", "SL;"},   {kSsb, Control::HighCut, 2400, "SH07;", "SH;"},
        {kSsb, Control::Notch, 1490, "BP056;", "BP;"},  {kCw, Control::Width, 300, "FW0300;", "FW;"},
        {kCw, Control::Shift, 650, "IS 0650;", "IS;"},  {kCw, Control::Notch, 810, "BP024;", "BP;"},
    };
    for (const auto &one : kCases) {
        Bench bench(one.from);
        drag(bench.editor, one.control, one.hz);
        bench.editor.release();
        TEST_ASSERT_EQUAL_STRING(one.set, bench.run(280).c_str());
        TEST_ASSERT_EQUAL_STRING(one.asked, bench.run(1000).c_str());
    }

    FilterReadings width_shift = kSsb;
    width_shift.width_shift = true;
    Bench bench(width_shift);
    drag(bench.editor, Control::Width, 2000);
    bench.editor.release();
    TEST_ASSERT_EQUAL_STRING("SL12;", bench.run(100).c_str());
    drag(bench.editor, Control::Shift, 1500);
    bench.editor.release();
    TEST_ASSERT_EQUAL_STRING("SH05;SL;SH;", bench.run(1000).c_str());
}

void test_a_touch_that_changes_nothing_sends_nothing() {
    Bench bench(kSsb);
    bench.editor.hold(Control::LowCut);
    for (const float distance : {0.0f, 5.0f, -5.0f, 12.0f, 0.0f}) bench.editor.pull(distance, kPerHz);
    bench.editor.release();
    TEST_ASSERT_TRUE(bench.editor.idle());
    TEST_ASSERT_EQUAL_STRING("", bench.run(2000).c_str());
}

// A finger from end to end within a second, 50 times per second
void test_at_most_ten_per_second_and_always_the_last() {
    Bench bench(kSsb);
    int messages = 0;
    bench.editor.hold(Control::LowCut);
    for (int i = 0; i < 50; i++) {
        bench.editor.pull(i * 4, kPerHz);
        for (const char letter : bench.run(20)) messages += letter == ';';
    }
    TEST_ASSERT_INT_WITHIN(2, 9, messages);
    bench.editor.release();
    TEST_ASSERT_EQUAL_INT(1000, low(bench.editor));
    const std::string rest = bench.run(600);
    TEST_ASSERT_TRUE(rest == "SL11;SL;" || rest == "SL;");
}

void test_two_changes_share_the_ten_per_second() {
    Bench bench(kSsb);
    int messages = 0;
    for (int i = 0; i < 50; i++) {
        drag(bench.editor, i % 2 ? Control::LowCut : Control::Notch, 300 + i * 14);
        for (const char letter : bench.run(20)) messages += letter == ';';
    }
    TEST_ASSERT_LESS_OR_EQUAL_INT(11, messages);
}

void test_the_radio_does_not_move_a_held_handle() {
    Bench bench(kSsb);
    drag(bench.editor, Control::LowCut, 500);
    TEST_ASSERT_EQUAL_STRING("SL06;", bench.run(60).c_str());
    FilterReadings other = kSsb;
    other.sl = 8;
    other.sh = 7;
    bench.editor.set_radio(other);
    TEST_ASSERT_EQUAL_INT(500, low(bench.editor));
    TEST_ASSERT_EQUAL_INT(2400, filter_view(bench.editor.shown()).high_hz);  // The other handle may move
    TEST_ASSERT_EQUAL_STRING("", bench.run(3000).c_str());                   // Not asked while the finger is there
    TEST_ASSERT_EQUAL_INT(500, low(bench.editor));
}

void test_afterwards_the_radio_is_right() {
    // It took another value
    Bench bench(kSsb);
    drag(bench.editor, Control::LowCut, 500);
    bench.editor.release();
    TEST_ASSERT_EQUAL_STRING("SL06;SL;", bench.run(400).c_str());
    TEST_ASSERT_EQUAL_INT(500, low(bench.editor));
    FilterReadings told = kSsb;
    told.sl = 5;
    bench.editor.set_radio(told);
    TEST_ASSERT_EQUAL_INT(400, low(bench.editor));
    TEST_ASSERT_TRUE(bench.editor.idle());

    // It did not take it: the answer is the old value
    drag(bench.editor, Control::LowCut, 900);
    bench.editor.release();
    TEST_ASSERT_EQUAL_STRING("SL10;SL;", bench.run(400).c_str());
    bench.run(900);
    TEST_ASSERT_EQUAL_INT(900, low(bench.editor));
    bench.run(100);
    TEST_ASSERT_EQUAL_INT(400, low(bench.editor));
    TEST_ASSERT_TRUE(bench.editor.idle());

    // It took it
    drag(bench.editor, Control::LowCut, 900);
    bench.editor.release();
    bench.run(400);
    told.sl = 10;
    bench.editor.set_radio(told);
    TEST_ASSERT_TRUE(bench.editor.idle());
    TEST_ASSERT_EQUAL_INT(900, low(bench.editor));
}

void test_a_full_queue_loses_nothing() {
    Bench bench(kSsb);
    s_queue_full = true;
    drag(bench.editor, Control::HighCut, 2000);
    bench.editor.release();
    TEST_ASSERT_EQUAL_STRING("", bench.run(500).c_str());
    s_queue_full = false;
    TEST_ASSERT_EQUAL_STRING("SH05;", bench.run(100).c_str());
}

// Each try that fails is an error in the log
void test_a_full_queue_is_not_tried_more_often() {
    Bench bench(kSsb);
    s_queue_full = true;
    bench.editor.hold(Control::LowCut);
    for (int i = 0; i < 50; i++) {
        bench.editor.pull(i * 4, kPerHz);
        bench.run(20);
    }
    TEST_ASSERT_INT_WITHIN(2, 9, s_tries);
    s_queue_full = false;
    TEST_ASSERT_EQUAL_STRING("SL11;", bench.run(100).c_str());
}

void test_notch_keys() {
    Bench bench(kSsb);
    bench.editor.step_notch(1);
    TEST_ASSERT_EQUAL_STRING("BP041;", bench.run(100).c_str());
    for (int i = 0; i < 20; i++) {  // Held: every 90 ms
        bench.editor.step_notch(1);
        TEST_ASSERT_TRUE(bench.run(80).find("BP;") == std::string::npos);
    }
    TEST_ASSERT_EQUAL_INT(61, bench.editor.shown().notch_position);
    TEST_ASSERT_EQUAL_STRING("BP061;BP;", bench.run(500).c_str());

    for (const auto &[start, steps, end] : {std::tuple{127, 1, 127}, std::tuple{0, -1, 0}, std::tuple{126, 1, 127}}) {
        FilterReadings r = kSsb;
        r.notch_position = start;
        Bench at_end(r);
        at_end.editor.step_notch(steps);
        TEST_ASSERT_EQUAL_INT(end, at_end.editor.shown().notch_position);
        TEST_ASSERT_EQUAL_INT(start == end, at_end.editor.idle());
    }
    for (const int notch : {-1, 0, 1}) {
        FilterReadings r = kSsb;
        r.notch = notch;
        Bench off(r);
        off.editor.step_notch(1);
        off.editor.hold(Control::Notch);
        off.editor.pull(200, kPerHz);
        TEST_ASSERT_TRUE(off.editor.idle());
    }
}

// The numbers of SH and SL mean something else then
void test_another_mode_or_filter_ends_a_change() {
    FilterReadings filter_b = kSsb, lsb = kSsb, usb_data = kSsb, am = kSsb;
    filter_b.filter = 2;
    lsb.cat_mode = 1;
    usb_data.data = true;
    am.cat_mode = 5;
    for (const FilterReadings &next : {kCw, filter_b, lsb, usb_data, am}) {
        Bench bench(kSsb);
        drag(bench.editor, Control::LowCut, 500);
        bench.editor.set_radio(next);
        bench.editor.pull(200, kPerHz);  // The finger is still there, but does not hold anything now
        TEST_ASSERT_TRUE(bench.editor.idle());
        TEST_ASSERT_TRUE(bench.editor.shown() == next);
        TEST_ASSERT_EQUAL_STRING("", bench.run(1000).c_str());
    }
}

// The notch is one value for every mode. ARCI may have told an older one than the last that was sent
void test_another_filter_keeps_the_question_for_the_notch() {
    FilterReadings filter_b = kSsb;
    filter_b.filter = 2;
    for (const FilterReadings &next : {kCw, filter_b}) {
        Bench bench(kSsb);
        drag(bench.editor, Control::Notch, 1490);
        TEST_ASSERT_EQUAL_STRING("BP056;", bench.run(60).c_str());
        bench.editor.set_radio(next);
        bench.editor.pull(300, kPerHz);
        TEST_ASSERT_EQUAL_INT(56, bench.editor.shown().notch_position);
        TEST_ASSERT_EQUAL_STRING("BP;", bench.run(2000).c_str());

        drag(bench.editor, Control::Notch, next.cat_mode == 3 ? 1000 : 1800);
        bench.editor.set_radio(kSsb);  // Not sent yet
        TEST_ASSERT_TRUE(bench.editor.idle());
        TEST_ASSERT_EQUAL_STRING("", bench.run(1000).c_str());
    }
}

// ARCI can tell the mode of IF first and that of MD and DA afterwards. That is the same mode
void test_the_two_ways_to_tell_data_are_the_same() {
    FilterReadings data = kSsb, data_from_if = kSsb;
    data.data = true;
    data_from_if.cat_mode = 12;
    Bench bench(data);
    drag(bench.editor, Control::LowCut, 500);
    bench.editor.set_radio(data_from_if);
    TEST_ASSERT_FALSE(bench.editor.idle());
    TEST_ASSERT_EQUAL_INT(500, low(bench.editor));
}

void test_a_finger_goes_one_step_after_the_other() {
    Bench bench(kSsb);  // 200 to 300 Hz is 20 long: it changes 3 past the middle
    bench.editor.hold(Control::LowCut);
    const struct {
        float distance;
        int hz;
    } kPlaces[] = {{12.9f, 200}, {13, 300}, {7.1f, 300}, {6.9f, 200}, {13, 300}, {32.9f, 300}, {33, 400}, {53, 500}, {47.1f, 500}, {-13, 100},
                   {-30, 50}, {-42, 0}, {-400, 0}, {13, 300}, {400, 1000}};
    for (const auto &[distance, hz] : kPlaces) {
        bench.editor.pull(distance, kPerHz);
        TEST_ASSERT_EQUAL_INT(hz, low(bench.editor));
    }
    bench.editor.pull(400, 0.1f);  // Another ruler: 1000 Hz is now under the finger
    bench.editor.pull(393, 0.1f);
    TEST_ASSERT_EQUAL_INT(1000, low(bench.editor));
    bench.editor.pull(390, 0.1f);
    TEST_ASSERT_EQUAL_INT(900, low(bench.editor));
}

void test_the_notch_stays_under_the_finger() {
    Bench bench(kSsb);
    bench.editor.hold(Control::Notch);
    for (int distance = 0; distance < 200; distance++) {
        bench.editor.pull(distance, kPerHz);
        TEST_ASSERT_FLOAT_WITHIN(6, distance, (manual_notch_hz(bench.editor.shown()) - 1150) * kPerHz);
    }
}

void test_cancel() {
    Bench bench(kSsb);
    drag(bench.editor, Control::LowCut, 500);
    bench.editor.cancel();
    bench.editor.pull(200, kPerHz);
    TEST_ASSERT_TRUE(bench.editor.idle());
    TEST_ASSERT_EQUAL_INT(200, low(bench.editor));

    // What the radio has already got is asked back
    drag(bench.editor, Control::LowCut, 500);
    TEST_ASSERT_EQUAL_STRING("SL06;", bench.run(20).c_str());
    drag(bench.editor, Control::LowCut, 800);
    bench.editor.cancel();
    TEST_ASSERT_EQUAL_INT(500, low(bench.editor));
    TEST_ASSERT_EQUAL_STRING("SL;", bench.run(500).c_str());
}

void test_the_ruler_stands_still_under_a_finger() {
    Bench bench(kCw);
    const FilterRuler small = bench.editor.ruler();
    TEST_ASSERT_EQUAL_INT(1450, small.to_hz);
    drag(bench.editor, Control::Width, 1000);
    TEST_ASSERT_TRUE(bench.editor.ruler() == small);
    drag(bench.editor, Control::Width, 2500);  // No room any more
    TEST_ASSERT_EQUAL_INT(1950, bench.editor.ruler().to_hz);
    drag(bench.editor, Control::Width, 100);
    TEST_ASSERT_EQUAL_INT(1950, bench.editor.ruler().to_hz);
    bench.editor.release();
    TEST_ASSERT_TRUE(bench.editor.ruler() == small);
}

// 1660 Hz, left over from SSB, on a CW filter
void test_the_ruler_with_the_notch_stands_still_too() {
    FilterReadings r = kCw;
    r.notch_position = 64;
    Bench bench(r);
    TEST_ASSERT_EQUAL_INT(1450, bench.editor.ruler().to_hz);
    TEST_ASSERT_EQUAL_INT(3600, bench.editor.ruler_with_notch().to_hz);
    drag(bench.editor, Control::Notch, 700);
    TEST_ASSERT_EQUAL_INT(3600, bench.editor.ruler_with_notch().to_hz);
    bench.editor.release();
    TEST_ASSERT_EQUAL_INT(1450, bench.editor.ruler_with_notch().to_hz);
    drag(bench.editor, Control::Notch, 1660);
    TEST_ASSERT_EQUAL_INT(3600, bench.editor.ruler_with_notch().to_hz);
}

}  // namespace

void setUp() {
    s_sent.clear();
    s_queue_full = false;
    s_tries = 0;
}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_each_control_sends_and_asks);
    RUN_TEST(test_a_touch_that_changes_nothing_sends_nothing);
    RUN_TEST(test_at_most_ten_per_second_and_always_the_last);
    RUN_TEST(test_two_changes_share_the_ten_per_second);
    RUN_TEST(test_the_radio_does_not_move_a_held_handle);
    RUN_TEST(test_afterwards_the_radio_is_right);
    RUN_TEST(test_a_full_queue_loses_nothing);
    RUN_TEST(test_a_full_queue_is_not_tried_more_often);
    RUN_TEST(test_notch_keys);
    RUN_TEST(test_another_mode_or_filter_ends_a_change);
    RUN_TEST(test_another_filter_keeps_the_question_for_the_notch);
    RUN_TEST(test_the_two_ways_to_tell_data_are_the_same);
    RUN_TEST(test_a_finger_goes_one_step_after_the_other);
    RUN_TEST(test_the_notch_stays_under_the_finger);
    RUN_TEST(test_cancel);
    RUN_TEST(test_the_ruler_stands_still_under_a_finger);
    RUN_TEST(test_the_ruler_with_the_notch_stands_still_too);
    return UNITY_END();
}

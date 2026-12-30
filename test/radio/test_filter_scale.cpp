#include "filter_scale.h"

#include <initializer_list>
#include <span>

#include "unity.h"

using namespace radio;

namespace {

constexpr int kLsb = 1, kUsb = 2, kCw = 3, kFm = 4, kAm = 5, kFsk = 6, kCwR = 7, kFskR = 9, kDataLsb = 11, kDataUsb = 12;

// Everything known, in the middle of the tables
FilterReadings in_mode(int cat_mode, bool width_shift = false, bool data = false) {
    return {.cat_mode = cat_mode,
            .data = data,
            .width_shift = width_shift && !data,
            .data_width_shift = width_shift && data,
            .filter = 1,
            .sh = cat_mode == kAm ? 1 : 8,
            .sl = cat_mode == kAm ? 1 : 3,
            .fw_hz = 500,
            .pitch_hz = 700,
            .shift_hz = 700,
            .notch = 2,
            .notch_position = 40};
}

// From the first step to the last one and back, one by one
void check_steps(FilterReadings r, FilterControl control, std::span<const int> hz, bool by_index) {
    const int last = static_cast<int>(hz.size()) - 1;
    const auto check_all = [&](int from, int to, int way) {
        for (int i = from; i != to; i += way) {
            TEST_ASSERT_EQUAL_INT(hz[i], hz_of(r, control));
            const int next = next_value(r, control, way);
            TEST_ASSERT_EQUAL_INT(by_index ? i + way : hz[i + way], next);
            set_value(r, command_of(filter_kind(r), control), next);
        }
        TEST_ASSERT_EQUAL_INT(hz[to], hz_of(r, control));
        TEST_ASSERT_EQUAL_INT(-1, next_value(r, control, way));
    };
    set_value(r, command_of(filter_kind(r), control), by_index ? 0 : hz[0]);
    check_all(0, last, 1);
    check_all(last, 0, -1);
}
void check_steps(const FilterReadings &r, FilterControl control, std::initializer_list<int> hz, bool by_index) {
    check_steps(r, control, std::span(hz.begin(), hz.size()), by_index);
}

void test_kind_follows_mode_data_and_menus() {
    TEST_ASSERT_TRUE(filter_kind({}) == FilterKind::Unknown);
    for (const int mode : {kLsb, kUsb}) {
        TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .data_width_shift = true}) == FilterKind::Cuts);
        TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .width_shift = true}) == FilterKind::WidthShift);
        TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .data = true, .width_shift = true}) == FilterKind::Cuts);
        TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .data = true, .data_width_shift = true}) == FilterKind::WidthShift);
    }
    for (const int mode : {kDataLsb, kDataUsb}) {
        TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .width_shift = true}) == FilterKind::Cuts);
        TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .data_width_shift = true}) == FilterKind::WidthShift);
    }
    for (const int mode : {kCw, kCwR}) TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode, .width_shift = true}) == FilterKind::Cw);
    for (const int mode : {kFsk, kFskR}) TEST_ASSERT_TRUE(filter_kind({.cat_mode = mode}) == FilterKind::Fsk);
    TEST_ASSERT_TRUE(filter_kind({.cat_mode = kAm}) == FilterKind::AmCuts);
    TEST_ASSERT_TRUE(filter_kind({.cat_mode = kFm, .data = true}) == FilterKind::FmCuts);
}

void expect_edges(const FilterReadings &r, int low_hz, int high_hz, int width_hz) {
    const FilterView view = filter_view(r);
    TEST_ASSERT_TRUE(view.known());
    TEST_ASSERT_EQUAL_INT(low_hz, view.low_hz);
    TEST_ASSERT_EQUAL_INT(high_hz, view.high_hz);
    TEST_ASSERT_EQUAL_INT(width_hz, view.width_hz);
}

void test_edges_of_each_kind() {
    for (const int mode : {kLsb, kUsb, kFm, kDataLsb, kDataUsb}) expect_edges({.cat_mode = mode, .sh = 9, .sl = 3}, 200, 2800, 2600);
    expect_edges({.cat_mode = kAm, .sh = 3, .sl = 1}, 100, 5000, 4900);
    expect_edges({.cat_mode = kUsb, .width_shift = true, .sh = 5, .sl = 10}, 1000, 2000, 1000);
    expect_edges({.cat_mode = kUsb, .width_shift = true, .sh = 0, .sl = 13}, 0, 2250, 2500);  // Below 0 there is no sound
    for (const int mode : {kCw, kCwR}) {
        expect_edges({.cat_mode = mode, .fw_hz = 500, .pitch_hz = 600, .shift_hz = 800}, 550, 1050, 500);
        expect_edges({.cat_mode = mode, .fw_hz = 500, .pitch_hz = 600}, 350, 850, 500);
        expect_edges({.cat_mode = mode, .fw_hz = 500}, 450, 950, 500);
        expect_edges({.cat_mode = mode, .fw_hz = 2500, .pitch_hz = 700}, -550, 1950, 2500);
    }
    for (const int mode : {kFsk, kFskR}) expect_edges({.cat_mode = mode, .fw_hz = 500, .pitch_hz = 700, .shift_hz = 900}, 1950, 2450, 500);
}

void test_a_number_above_the_table_is_its_last_one() {
    expect_edges({.cat_mode = kUsb, .sh = 15, .sl = 15}, 1000, 5000, 4000);
    expect_edges({.cat_mode = kAm, .sh = 9, .sl = 9}, 300, 5000, 4700);
}

void test_edges_that_are_not_known() {
    for (const FilterReadings &r : {FilterReadings{}, FilterReadings{.cat_mode = kUsb}, FilterReadings{.cat_mode = kUsb, .sh = 9},
                                    FilterReadings{.cat_mode = kUsb, .sl = 3}, FilterReadings{.cat_mode = kCw, .sh = 9, .sl = 3},
                                    FilterReadings{.cat_mode = kFsk, .fw_hz = 1}}) {
        TEST_ASSERT_FALSE(filter_view(r).known());
    }
}

void test_notch_to_10_hz() {
    TEST_ASSERT_EQUAL_INT(300, notch_hz(0));
    TEST_ASSERT_EQUAL_INT(810, notch_hz(24));
    TEST_ASSERT_EQUAL_INT(1150, notch_hz(40));
    TEST_ASSERT_EQUAL_INT(2680, notch_hz(112));
    TEST_ASSERT_EQUAL_INT(3000, notch_hz(127));
    for (int position = 0; position <= kNotchPositions; position++) {
        FilterReadings r = in_mode(kUsb);
        r.notch_position = position;
        TEST_ASSERT_EQUAL_INT(position < 127 ? position + 1 : -1, next_value(r, FilterControl::Notch, 1));
        TEST_ASSERT_EQUAL_INT(position - 1, next_value(r, FilterControl::Notch, -1));
    }
}

void test_steps_of_ssb() {
    FilterReadings r = in_mode(kUsb);
    r.sh = 13;
    check_steps(r, FilterControl::LowCut, {0, 50, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000}, true);
    r.sl = 0;
    check_steps(r, FilterControl::HighCut, {1000, 1200, 1400, 1600, 1800, 2000, 2200, 2400, 2600, 2800, 3000, 3400, 4000, 5000}, true);
}

void test_steps_of_ssb_with_width_and_shift() {
    for (const bool data : {false, true}) {
        const FilterReadings r = in_mode(kUsb, true, data);
        check_steps(r, FilterControl::Width, {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000, 1500, 2000, 2500}, true);
        check_steps(r, FilterControl::Shift, {1000, 1100, 1200, 1300, 1400, 1500, 1600, 1700, 1750, 1800, 1900, 2000, 2100, 2210}, true);
        TEST_ASSERT_EQUAL_INT(-1, next_value(r, FilterControl::LowCut, 1));
        TEST_ASSERT_EQUAL_INT(-1, next_value(r, FilterControl::HighCut, 1));
    }
}

void test_steps_of_cw_fsk_am_and_fm() {
    check_steps(in_mode(kCw), FilterControl::Width, {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000, 1500, 2000, 2500}, false);
    check_steps(in_mode(kCwR), FilterControl::Shift, {300, 350, 400, 450, 500, 550, 600, 650, 700, 750, 800, 850, 900, 950, 1000}, false);
    check_steps(in_mode(kFsk), FilterControl::Width, {250, 500, 1000, 1500}, false);
    TEST_ASSERT_EQUAL_INT(-1, next_value(in_mode(kFsk), FilterControl::Shift, 1));
    check_steps(in_mode(kAm), FilterControl::LowCut, {0, 100, 200, 300}, true);
    check_steps(in_mode(kAm), FilterControl::HighCut, {2500, 3000, 4000, 5000}, true);
    check_steps(in_mode(kFm), FilterControl::HighCut, {1000, 1200, 1400, 1600, 1800, 2000, 2200, 2400, 2600, 2800, 3000, 3400, 4000, 5000}, true);
}

// ARCI or a knob can leave the CW shift anywhere
void test_a_value_between_two_steps() {
    FilterReadings r = in_mode(kCw);
    r.shift_hz = 724;
    TEST_ASSERT_EQUAL_INT(700, next_value(r, FilterControl::Shift, -1));
    TEST_ASSERT_EQUAL_INT(750, next_value(r, FilterControl::Shift, 1));
}

void test_the_cuts_stay_200_apart() {
    const auto to_the_end = [](FilterReadings &r, FilterControl control, int way) {
        for (int next = 0; (next = next_value(r, control, way)) >= 0;) set_value(r, command_of(filter_kind(r), control), next);
        TEST_ASSERT_TRUE(filter_view(r).width_hz >= 200);
    };
    for (int other = 0; other < 14; other++) {
        FilterReadings r = in_mode(kUsb);
        r.sl = 0;
        r.sh = other;
        to_the_end(r, FilterControl::LowCut, 1);
        r.sh = 13;
        r.sl = other < 12 ? other : 11;
        to_the_end(r, FilterControl::HighCut, -1);
    }
    FilterReadings r = in_mode(kUsb);
    r.sl = 10;  // 900: 1100 is no step of the high cut
    to_the_end(r, FilterControl::HighCut, -1);
    TEST_ASSERT_EQUAL_INT(1, r.sh);
}

void test_nothing_to_set() {
    const auto expect_none = [](const FilterReadings &r, FilterControl control) {
        TEST_ASSERT_EQUAL_INT(-1, next_value(r, control, 1));
        TEST_ASSERT_EQUAL_INT(-1, next_value(r, control, -1));
    };
    FilterReadings r = in_mode(kUsb);
    r.sl = -1;
    expect_none(r, FilterControl::HighCut);
    r = in_mode(kCw);
    r.fw_hz = 0;
    expect_none(r, FilterControl::Width);
    for (const int notch : {-1, 0, 1}) {
        r = in_mode(kUsb);
        r.notch = notch;
        expect_none(r, FilterControl::Notch);
        TEST_ASSERT_EQUAL_INT(0, manual_notch_hz(r));
    }
    expect_none(in_mode(kAm), FilterControl::Notch);
    expect_none(in_mode(kFm), FilterControl::Notch);
    expect_none({}, FilterControl::Notch);
}

void test_command_of_each_control() {
    using Control = FilterControl;
    using Command = FilterCommand;
    for (const FilterKind kind : {FilterKind::Cuts, FilterKind::AmCuts, FilterKind::FmCuts}) {
        TEST_ASSERT_TRUE(command_of(kind, Control::LowCut) == Command::SL);
        TEST_ASSERT_TRUE(command_of(kind, Control::HighCut) == Command::SH);
    }
    TEST_ASSERT_TRUE(command_of(FilterKind::WidthShift, Control::Width) == Command::SL);
    TEST_ASSERT_TRUE(command_of(FilterKind::WidthShift, Control::Shift) == Command::SH);
    TEST_ASSERT_TRUE(command_of(FilterKind::Cw, Control::Width) == Command::FW);
    TEST_ASSERT_TRUE(command_of(FilterKind::Cw, Control::Shift) == Command::IS);
    TEST_ASSERT_TRUE(command_of(FilterKind::Fsk, Control::Width) == Command::FW);
    TEST_ASSERT_TRUE(command_of(FilterKind::Cuts, Control::Notch) == Command::BP);
    for (const Command command : {Command::SH, Command::SL, Command::FW, Command::IS, Command::BP}) {
        FilterReadings r;
        set_value(r, command, 42);
        TEST_ASSERT_EQUAL_INT(42, value_of(r, command));
        TEST_ASSERT_FALSE(r == FilterReadings{});
    }
}

void test_ruler_of_each_mode() {
    const auto ruler_of = [](FilterReadings r) { return filter_ruler(filter_view(r)); };
    FilterReadings r = in_mode(kUsb);
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == ruler_of(r));
    r.sh = 11;  // 3400
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == ruler_of(r));
    r.sh = 12;
    TEST_ASSERT_TRUE((FilterRuler{0, 4200, 200, 1000}) == ruler_of(r));
    r.sh = 13;
    TEST_ASSERT_TRUE((FilterRuler{0, 5200, 200, 1000}) == ruler_of(r));
    TEST_ASSERT_TRUE((FilterRuler{0, 5200, 200, 1000}) == ruler_of(in_mode(kAm)));
    TEST_ASSERT_TRUE((FilterRuler{0, 5200, 200, 1000}) == ruler_of(in_mode(kFm)));
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == ruler_of(in_mode(kUsb, true)));
    TEST_ASSERT_TRUE((FilterRuler{0, 1450, 100, 200}) == ruler_of(in_mode(kCw)));
    TEST_ASSERT_TRUE((FilterRuler{1450, 2950, 100, 200}) == ruler_of(in_mode(kFsk)));
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == ruler_of({}));

    r = in_mode(kCw);
    for (const int width : {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000}) {
        r.fw_hz = width;
        TEST_ASSERT_TRUE((FilterRuler{0, 1450, 100, 200}) == ruler_of(r));
    }
    r.fw_hz = 2500;
    TEST_ASSERT_TRUE((FilterRuler{0, 2200, 100, 500}) == ruler_of(r));
}

// It is left where SSB had it, far above a CW filter and below or above an FSK one
void test_ruler_with_the_notch() {
    const FilterView cw = filter_view(in_mode(kCw)), fsk = filter_view(in_mode(kFsk)), ssb = filter_view(in_mode(kUsb));
    TEST_ASSERT_TRUE(filter_ruler(cw) == notch_ruler(cw, 0));
    TEST_ASSERT_TRUE(filter_ruler(cw) == notch_ruler(cw, 1450));
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == notch_ruler(cw, 1470));
    TEST_ASSERT_TRUE(filter_ruler(fsk) == notch_ruler(fsk, 2200));
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == notch_ruler(fsk, 300));
    TEST_ASSERT_TRUE((FilterRuler{0, 3600, 100, 500}) == notch_ruler(fsk, 3000));
    TEST_ASSERT_TRUE(filter_ruler(ssb) == notch_ruler(ssb, 3000));
}

void test_the_filter_always_fits_its_ruler() {
    for (const int mode : {kUsb, kCw, kFm, kAm, kFsk}) {
        for (const bool width_shift : {false, true}) {
            for (int sh = 0; sh < 14; sh++) {
                for (int sl = 0; sl < 14; sl++) {
                    for (int pitch = 300; pitch <= 1100; pitch += 50) {
                        FilterReadings r = in_mode(mode, width_shift);
                        r.sh = sh;
                        r.sl = sl;
                        r.fw_hz = 50 + sl * 188;
                        r.shift_hz = 300 + sh * 50;
                        r.pitch_hz = pitch;
                        const FilterView view = filter_view(r);
                        TEST_ASSERT_TRUE(filter_ruler(view).holds(view));
                        if (mode == kFsk && r.fw_hz > 1500) continue;  // The radio has none so wide
                        for (const int notch : {notch_hz(0), notch_hz(kNotchPositions)}) {
                            TEST_ASSERT_TRUE(notch_ruler(view, notch).holds(view));
                            TEST_ASSERT_TRUE(notch_ruler(view, notch).holds(notch));
                        }
                    }
                }
            }
        }
    }
}

void test_the_nearest_value() {
    using Kind = FilterKind;
    const auto check = [](Kind kind, FilterControl control, int hz, int wanted) {
        TEST_ASSERT_EQUAL_INT(wanted, nearest_value(kind, control, hz));
    };
    check(Kind::Cuts, FilterControl::LowCut, -100, 0);  // SL has the number of the step
    check(Kind::Cuts, FilterControl::LowCut, 340, 4);
    check(Kind::Cuts, FilterControl::LowCut, 350, 4);  // Of two equally near the lower one
    check(Kind::Cuts, FilterControl::HighCut, 100'000, 13);
    check(Kind::AmCuts, FilterControl::HighCut, 100'000, 3);
    check(Kind::WidthShift, FilterControl::Width, 100'000, 13);
    check(Kind::WidthShift, FilterControl::Shift, 1500, 5);
    check(Kind::Cw, FilterControl::Width, 1900, 2000);  // FW and IS are in Hz
    check(Kind::Cw, FilterControl::Shift, 1200, 1000);
    check(Kind::Fsk, FilterControl::Width, 100'000, 1500);
}

void test_which_modes_receive_the_lower_sideband() {
    for (int mode = 0; mode <= 12; ++mode) {
        // LSB, FSK, CW-R and LSB-DATA
        TEST_ASSERT_EQUAL(mode == 1 || mode == 6 || mode == 7 || mode == 11, radio::lower_sideband(mode));
    }
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_kind_follows_mode_data_and_menus);
    RUN_TEST(test_edges_of_each_kind);
    RUN_TEST(test_a_number_above_the_table_is_its_last_one);
    RUN_TEST(test_edges_that_are_not_known);
    RUN_TEST(test_notch_to_10_hz);
    RUN_TEST(test_steps_of_ssb);
    RUN_TEST(test_steps_of_ssb_with_width_and_shift);
    RUN_TEST(test_steps_of_cw_fsk_am_and_fm);
    RUN_TEST(test_a_value_between_two_steps);
    RUN_TEST(test_the_cuts_stay_200_apart);
    RUN_TEST(test_nothing_to_set);
    RUN_TEST(test_command_of_each_control);
    RUN_TEST(test_ruler_of_each_mode);
    RUN_TEST(test_ruler_with_the_notch);
    RUN_TEST(test_the_filter_always_fits_its_ruler);
    RUN_TEST(test_the_nearest_value);
    RUN_TEST(test_which_modes_receive_the_lower_sideband);
    return UNITY_END();
}

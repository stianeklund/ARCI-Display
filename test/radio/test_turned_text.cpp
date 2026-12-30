#include "turned_text.h"

#include "unity.h"

using namespace radio;
using Track = TurnedText::Track;

namespace {

void expect(const char *label, const char *short_label, const char *text, Track track, Control control, int value) {
    const TurnedText turned = turned_text({.control = control, .value = value});
    TEST_ASSERT_EQUAL_STRING(label, turned.label);
    TEST_ASSERT_EQUAL_STRING(short_label, turned.short_label);
    TEST_ASSERT_EQUAL_STRING(text, turned.text.data());
    TEST_ASSERT_EQUAL_INT(track, turned.track);
}

void test_levels() {
    expect("RF POWER", "PWR", "100 W", Track::Level, Control::Power, 100);
    expect("TX MONITOR", "MON", "9", Track::Level, Control::TxMonitor, 9);
    expect("CW CARRIER", "CARR", "50%", Track::Level, Control::CwCarrier, 50);
    expect("CW SPEED", "SPEED", "24 WPM", Track::Level, Control::KeyingSpeed, 24);
    expect("NR1 LEVEL", "NR1", "10", Track::Level, Control::Nr1Level, 10);
    expect("NB LEVEL", "NB", "4", Track::Level, Control::NbLevel, 4);
    expect("PROC INPUT", "IN", "50", Track::Level, Control::ProcInput, 50);
    expect("PROC OUTPUT", "OUT", "0", Track::Level, Control::ProcOutput, 0);
}

void test_nr2_speed_is_in_ms() {
    expect("NR2", "NR2", "2 ms", Track::Level, Control::Nr2Speed, 0);
    expect("NR2", "NR2", "20 ms", Track::Level, Control::Nr2Speed, 9);
}

void test_places_in_the_filter_have_no_track() {
    expect("NOTCH", "NOTCH", "300 Hz", Track::None, Control::Notch, 0);
    expect("NOTCH", "NOTCH", "1150 Hz", Track::None, Control::Notch, 40);
    expect("NOTCH", "NOTCH", "3000 Hz", Track::None, Control::Notch, 127);
    expect("IF SHIFT", "SHIFT", "1000 Hz", Track::None, Control::IfShift, 1000);
}

void test_values_of_the_filter() {
    const auto expect_filter = [](const char *label, const char *short_label, const char *text, FilterControl control,
                                  const FilterReadings &readings) {
        const TurnedText turned = turned_text(readings, control);
        TEST_ASSERT_EQUAL_STRING(label, turned.label);
        TEST_ASSERT_EQUAL_STRING(short_label, turned.short_label);
        TEST_ASSERT_EQUAL_STRING(text, turned.text.data());
        TEST_ASSERT_EQUAL_INT(Track::None, turned.track);
    };
    FilterReadings r = {.cat_mode = 2, .sh = 9, .sl = 3, .notch = 2, .notch_position = 40};
    expect_filter("LOW CUT", "LO CUT", "200 Hz", FilterControl::LowCut, r);
    expect_filter("HIGH CUT", "HI CUT", "2800 Hz", FilterControl::HighCut, r);
    expect_filter("NOTCH", "NOTCH", "1150 Hz", FilterControl::Notch, r);
    r = {.cat_mode = 3, .fw_hz = 500, .pitch_hz = 700, .shift_hz = 650};
    expect_filter("FILTER WIDTH", "WIDTH", "500 Hz", FilterControl::Width, r);
    expect_filter("IF SHIFT", "SHIFT", "650 Hz", FilterControl::Shift, r);
}

void test_offset_has_its_sign() {
    expect("RIT/XIT OFFSET", "OFFSET", "+120 Hz", Track::Offset, Control::RitXitOffset, 120);
    expect("RIT/XIT OFFSET", "OFFSET", "0 Hz", Track::Offset, Control::RitXitOffset, 0);
    expect("RIT/XIT OFFSET", "OFFSET", "\u22129999 Hz", Track::Offset, Control::RitXitOffset, -9999);
}

void test_data_is_on_or_off() {
    expect("DATA", "DATA", "ON", Track::None, Control::DataMode, 1);
    expect("DATA", "DATA", "OFF", Track::None, Control::DataMode, 0);
}

void test_gains_are_shown_up_to_100() {
    expect("AF GAIN", "AF", "45", Track::Level, Control::AfGain, 115);
    expect("AF GAIN", "AF", "100", Track::Level, Control::AfGain, 255);
    expect("AF GAIN", "AF", "MUTED", Track::Level, Control::AfGain, 0);
    expect("RF GAIN", "RF", "100", Track::Level, Control::RfGain, 255);
    expect("RF GAIN", "RF", "0", Track::Level, Control::RfGain, 0);
}

void test_ticks_go_from_end_to_end() {
    // The ranges of adjust_state.cpp
    constexpr Adjustment kValues[] = {
        {Control::Power, 50, 5, 100},     {Control::TxMonitor, 9, 0, 20},  {Control::CwCarrier, 50, 0, 100},
        {Control::KeyingSpeed, 24, 4, 60}, {Control::Nr1Level, 5, 1, 10},   {Control::Nr2Speed, 3, 0, 9},
        {Control::NbLevel, 5, 1, 10},     {Control::ProcInput, 50, 0, 100}, {Control::ProcOutput, 50, 0, 100},
        {Control::RitXitOffset, 120, -9999, 9999}, {Control::AfGain, 115, 0, 255}, {Control::RfGain, 255, 0, 255},
    };
    for (const Adjustment &value : kValues) {
        const TurnedText turned = turned_text(value);
        TEST_ASSERT_TRUE_MESSAGE(turned.ticks.size() >= 2 && turned.ticks.size() <= 5, turned.label);
        TEST_ASSERT_EQUAL_FLOAT_MESSAGE(0, value.fraction_of(turned.ticks.front().value), turned.label);
        TEST_ASSERT_EQUAL_FLOAT_MESSAGE(1, value.fraction_of(turned.ticks.back().value), turned.label);
    }
    TEST_ASSERT_TRUE(turned_text({.control = Control::Notch}).ticks.empty());
}

void test_each_value_has_its_meter_on_transmit() {
    using Judge = TurnedText::Judge;
    constexpr struct { Control control; Judge judge; } kExpected[] = {
        {Control::Power, Judge::Swr},     {Control::KeyingSpeed, Judge::Swr}, {Control::TxMonitor, Judge::Alc},
        {Control::CwCarrier, Judge::Alc}, {Control::ProcOutput, Judge::Alc},  {Control::ProcInput, Judge::Compression},
        {Control::RitXitOffset, Judge::Swr},
    };
    for (const auto &e : kExpected) TEST_ASSERT_EQUAL_INT(e.judge, turned_text({.control = e.control}).judge);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_levels);
    RUN_TEST(test_nr2_speed_is_in_ms);
    RUN_TEST(test_places_in_the_filter_have_no_track);
    RUN_TEST(test_values_of_the_filter);
    RUN_TEST(test_offset_has_its_sign);
    RUN_TEST(test_data_is_on_or_off);
    RUN_TEST(test_gains_are_shown_up_to_100);
    RUN_TEST(test_ticks_go_from_end_to_end);
    RUN_TEST(test_each_value_has_its_meter_on_transmit);
    return UNITY_END();
}

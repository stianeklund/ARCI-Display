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
    expect("CW SPEED", "WPM", "24 WPM", Track::Level, Control::KeyingSpeed, 24);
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

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_levels);
    RUN_TEST(test_nr2_speed_is_in_ms);
    RUN_TEST(test_places_in_the_filter_have_no_track);
    RUN_TEST(test_offset_has_its_sign);
    RUN_TEST(test_data_is_on_or_off);
    RUN_TEST(test_gains_are_shown_up_to_100);
    return UNITY_END();
}

#include "radio_text.h"

#include <climits>

#include "unity.h"

using namespace radio;

namespace {

void test_frequency_has_points_between_mhz_khz_and_hz() {
    TEST_ASSERT_EQUAL_STRING("14.195.000", frequency_text(14195000).data());
    TEST_ASSERT_EQUAL_STRING("0.475.500", frequency_text(475500).data());
    TEST_ASSERT_EQUAL_STRING("7.005.030", frequency_text(7005030).data());
    TEST_ASSERT_EQUAL_STRING("145.500.000", frequency_text(145500000).data());
    TEST_ASSERT_EQUAL_STRING("0.000.000", frequency_text(0).data());
    TEST_ASSERT_EQUAL_STRING("4294.967.295", frequency_text(UINT32_MAX).data());
}

void test_offset_is_in_khz_with_its_sign() {
    TEST_ASSERT_EQUAL_STRING("+1.20", offset_text(1200).data());
    TEST_ASSERT_EQUAL_STRING("+0.01", offset_text(10).data());
    TEST_ASSERT_EQUAL_STRING("\u22121.23", offset_text(-1230).data());
    TEST_ASSERT_EQUAL_STRING("\u22129.99", offset_text(-9990).data());
}

void test_no_offset_has_no_sign() {
    TEST_ASSERT_EQUAL_STRING("0", offset_text(0).data());
    TEST_ASSERT_EQUAL_STRING("0", offset_text(9).data());
    TEST_ASSERT_EQUAL_STRING("0", offset_text(-9).data());
}

void test_offset_never_shows_more_than_the_radio_has() {
    TEST_ASSERT_EQUAL_STRING("+9.99", offset_text(9999).data());
    TEST_ASSERT_EQUAL_STRING("\u22122147483.64", offset_text(INT_MIN).data());
}

void test_memory_channels_are_named_as_on_the_radio() {
    TEST_ASSERT_EQUAL_STRING("00", memory_channel_text(0).data());
    TEST_ASSERT_EQUAL_STRING("07", memory_channel_text(7).data());
    TEST_ASSERT_EQUAL_STRING("99", memory_channel_text(99).data());
    TEST_ASSERT_EQUAL_STRING("P00", memory_channel_text(100).data());
    TEST_ASSERT_EQUAL_STRING("P03", memory_channel_text(103).data());
    TEST_ASSERT_EQUAL_STRING("P09", memory_channel_text(109).data());
    TEST_ASSERT_EQUAL_STRING("E00", memory_channel_text(110).data());
    TEST_ASSERT_EQUAL_STRING("E09", memory_channel_text(119).data());
    TEST_ASSERT_EQUAL_STRING("120", memory_channel_text(120).data());
    TEST_ASSERT_EQUAL_STRING("999", memory_channel_text(999).data());
}

void test_no_memory_channel_has_no_text() {
    TEST_ASSERT_EQUAL_STRING("", memory_channel_text(-1).data());
    TEST_ASSERT_EQUAL_STRING("", memory_channel_text(1000).data());
}

void test_mode_names() {
    const char *const names[] = {"---", "LSB", "USB", "CW", "FM", "AM", "FSK", "CW-R", "---", "FSK-R", "---"};
    for (int mode = 0; mode <= 10; mode++) TEST_ASSERT_EQUAL_STRING(names[mode], mode_name(mode));
    TEST_ASSERT_EQUAL_STRING("---", mode_name(-1));
}

void test_agc_names() {
    TEST_ASSERT_EQUAL_STRING("OFF", agc_name(0));
    TEST_ASSERT_EQUAL_STRING("SLOW", agc_name(1));
    TEST_ASSERT_EQUAL_STRING("FAST", agc_name(2));
    TEST_ASSERT_EQUAL_STRING("?", agc_name(3));
    TEST_ASSERT_EQUAL_STRING("?", agc_name(-1));
}

void test_clock_has_no_time_until_it_is_set() {
    TEST_ASSERT_FALSE(clock_is_set(0));
    TEST_ASSERT_EQUAL_STRING("--:--:--", clock_text(0).data());
    TEST_ASSERT_EQUAL_STRING("--:--:--", clock_text(-1).data());
    TEST_ASSERT_EQUAL_STRING("--:--:--", clock_text(66030).data());      // 18:20:30 after the start of the clock
    TEST_ASSERT_EQUAL_STRING("--:--:--", clock_text(978307199).data());  // 31 December 2000, 23:59:59
}

void test_clock_shows_utc() {
    TEST_ASSERT_TRUE(clock_is_set(978307200));
    TEST_ASSERT_EQUAL_STRING("00:00:00", clock_text(978307200).data());
    TEST_ASSERT_EQUAL_STRING("23:31:30", clock_text(1234567890).data());
    TEST_ASSERT_EQUAL_STRING("03:14:08", clock_text(2147483648).data());  // The first second after 2038
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_frequency_has_points_between_mhz_khz_and_hz);
    RUN_TEST(test_offset_is_in_khz_with_its_sign);
    RUN_TEST(test_no_offset_has_no_sign);
    RUN_TEST(test_offset_never_shows_more_than_the_radio_has);
    RUN_TEST(test_memory_channels_are_named_as_on_the_radio);
    RUN_TEST(test_no_memory_channel_has_no_text);
    RUN_TEST(test_mode_names);
    RUN_TEST(test_agc_names);
    RUN_TEST(test_clock_has_no_time_until_it_is_set);
    RUN_TEST(test_clock_shows_utc);
    return UNITY_END();
}

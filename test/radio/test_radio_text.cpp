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

void test_band_names() {
    TEST_ASSERT_EQUAL_STRING("160 m", band_name(1840000));
    TEST_ASSERT_EQUAL_STRING("80 m", band_name(3700000));
    TEST_ASSERT_EQUAL_STRING("60 m", band_name(5355000));
    TEST_ASSERT_EQUAL_STRING("40 m", band_name(7100000));
    TEST_ASSERT_EQUAL_STRING("30 m", band_name(10120000));
    TEST_ASSERT_EQUAL_STRING("20 m", band_name(14195000));
    TEST_ASSERT_EQUAL_STRING("17 m", band_name(18130000));
    TEST_ASSERT_EQUAL_STRING("15 m", band_name(21250000));
    TEST_ASSERT_EQUAL_STRING("12 m", band_name(24940000));
    TEST_ASSERT_EQUAL_STRING("10 m", band_name(28400000));
    TEST_ASSERT_EQUAL_STRING("6 m", band_name(50150000));
}

void test_band_edges_belong_to_the_band() {
    TEST_ASSERT_EQUAL_STRING("20 m", band_name(14000000));
    TEST_ASSERT_EQUAL_STRING("20 m", band_name(14350000));
    TEST_ASSERT_EQUAL_STRING("\u2013", band_name(13999999));
    TEST_ASSERT_EQUAL_STRING("\u2013", band_name(14350001));
    TEST_ASSERT_EQUAL_STRING("\u2013", band_name(0));
    TEST_ASSERT_EQUAL_STRING("\u2013", band_name(144300000));
}

void test_split_offset_loses_decimals_as_it_grows() {
    TEST_ASSERT_EQUAL_STRING("+5.0", split_offset_text(14195000, 14200000).data());
    TEST_ASSERT_EQUAL_STRING("+7.3", split_offset_text(14195000, 14202300).data());
    TEST_ASSERT_EQUAL_STRING("\u22129.7", split_offset_text(50323000, 50313300).data());
    TEST_ASSERT_EQUAL_STRING("+99.9", split_offset_text(14000000, 14099900).data());
    TEST_ASSERT_EQUAL_STRING("+100", split_offset_text(14000000, 14100000).data());
    TEST_ASSERT_EQUAL_STRING("+198", split_offset_text(14150000, 14347500).data());
    TEST_ASSERT_EQUAL_STRING("\u2212999", split_offset_text(15000000, 14001000).data());
    TEST_ASSERT_EQUAL_STRING("+1.0M", split_offset_text(14000000, 15000000).data());
    TEST_ASSERT_EQUAL_STRING("\u221235.9M", split_offset_text(50100000, 14200000).data());
}

void test_split_offset_is_rounded_without_an_extra_digit() {
    TEST_ASSERT_EQUAL_STRING("+100", split_offset_text(14000000, 14099960).data());
    TEST_ASSERT_EQUAL_STRING("+1.0M", split_offset_text(14000000, 14999600).data());
    TEST_ASSERT_EQUAL_STRING("+0.0", split_offset_text(14000000, 14000000).data());
    TEST_ASSERT_EQUAL_STRING("+0.0", split_offset_text(14000000, 13999960).data());
    TEST_ASSERT_EQUAL_STRING("\u22124295.0M", split_offset_text(UINT32_MAX, 0).data());
}

void test_filter_width() {
    TEST_ASSERT_EQUAL_STRING("50", filter_width_text(50).data());
    TEST_ASSERT_EQUAL_STRING("500", filter_width_text(500).data());
    TEST_ASSERT_EQUAL_STRING("999", filter_width_text(999).data());
    TEST_ASSERT_EQUAL_STRING("1.0k", filter_width_text(1000).data());
    TEST_ASSERT_EQUAL_STRING("2.6k", filter_width_text(2600).data());
    TEST_ASSERT_EQUAL_STRING("2.4k", filter_width_text(2350).data());
    TEST_ASSERT_EQUAL_STRING("5.0k", filter_width_text(5000).data());
    TEST_ASSERT_EQUAL_STRING("", filter_width_text(0).data());
    TEST_ASSERT_EQUAL_STRING("", filter_width_text(-100).data());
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
    RUN_TEST(test_band_names);
    RUN_TEST(test_band_edges_belong_to_the_band);
    RUN_TEST(test_split_offset_loses_decimals_as_it_grows);
    RUN_TEST(test_split_offset_is_rounded_without_an_extra_digit);
    RUN_TEST(test_filter_width);
    return UNITY_END();
}

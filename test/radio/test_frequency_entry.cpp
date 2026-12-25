#include "frequency_entry.h"

#include "unity.h"

using namespace radio;

namespace {

constexpr TransverterOffset kNone = {};
constexpr TransverterOffset k2m = {.kind = TransverterOffset::Kind::ByArci, .hz = 116'000'000};

FrequencyEntry typed(const char *keys) {
    FrequencyEntry entry;
    for (; *keys; keys++) entry.type(*keys);
    return entry;
}

// 0: not a frequency of the radio
void expect_hz(uint32_t hz, const char *keys, const TransverterOffset &offset = kNone) {
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(hz, typed(keys).hz(offset).value_or(0), keys);
}

void test_two_points_are_hz() {
    expect_hz(14'195'500, "14.195.500");
    expect_hz(14'195'500, "14.195.5");
    expect_hz(14'195'000, "14.195.");
    expect_hz(14'150'000, "14.1.5");  // As the mockup reads it
    expect_hz(195'500, ".195.5");
}

void test_one_point_or_none() {
    expect_hz(14'195'500, "14195500");
    expect_hz(14'195'500, "14.1955");
    expect_hz(14'195'500, "14195.5");
    expect_hz(14'000'000, "14");
    expect_hz(14'000'000, "14.");
    expect_hz(14'200'000, "14.2");
    expect_hz(500'000, ".5");
    expect_hz(7'100'000, "7100");
    expect_hz(100'000, "100");
    expect_hz(60'000'000, "60000");  // Still kHz
    expect_hz(60'001, "60001");      // Hz
    expect_hz(475'500, "475.5");
    expect_hz(14'195'501, "14.1955006");  // To the nearest Hz
}

void test_limits_of_the_radio() {
    expect_hz(30'000, "0.03");
    expect_hz(0, "0.02999");
    expect_hz(60'000'000, "60");
    expect_hz(0, "60.000001");
    expect_hz(0, "99");
    expect_hz(0, "141955000");
    expect_hz(0, "0");
}

void test_no_number_is_no_frequency() {
    expect_hz(0, "");
    expect_hz(0, ".");
    expect_hz(0, "..");
}

void test_with_a_transverter_what_the_screen_shows_is_typed() {
    expect_hz(144'200'000, "144.2", k2m);
    expect_hz(144'200'000, "144.200.000", k2m);
    expect_hz(144'200'000, "144200", k2m);
    expect_hz(144'200'000, "144200000", k2m);
    expect_hz(144'000'000, "144", k2m);
    expect_hz(0, "14.195", k2m);
    expect_hz(0, "177", k2m);
    expect_hz(144'200, "144.2");  // Without one it is kHz
}

void test_what_was_typed_is_shown() {
    FrequencyEntry entry = typed("14.2");
    TEST_ASSERT_EQUAL_STRING("14.2", entry.text());
    entry.erase();
    TEST_ASSERT_EQUAL_STRING("14.", entry.text());
    entry.erase();
    entry.type('0');
    TEST_ASSERT_EQUAL_STRING("140", entry.text());
    for (int i = 0; i < 5; i++) entry.erase();
    TEST_ASSERT_TRUE(entry.empty());
    TEST_ASSERT_EQUAL_STRING("", entry.text());
    entry = typed("7.1");
    entry.clear();
    TEST_ASSERT_TRUE(entry.empty());
}

void test_no_more_than_nine_digits_and_two_points() {
    TEST_ASSERT_EQUAL_STRING("144.200.000", typed("144.200.0009").text());
    TEST_ASSERT_EQUAL_STRING("123456789", typed("1234567890").text());
    TEST_ASSERT_EQUAL_STRING("1.2.34", typed("1.2.3.4").text());
    TEST_ASSERT_EQUAL_STRING("12", typed("1a-2 ").text());
    FrequencyEntry entry = typed("1.2.3");
    entry.erase();
    entry.erase();
    entry.type('.');  // A point that was deleted can be typed again
    TEST_ASSERT_EQUAL_STRING("1.2.", entry.text());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_two_points_are_hz);
    RUN_TEST(test_one_point_or_none);
    RUN_TEST(test_limits_of_the_radio);
    RUN_TEST(test_no_number_is_no_frequency);
    RUN_TEST(test_with_a_transverter_what_the_screen_shows_is_typed);
    RUN_TEST(test_what_was_typed_is_shown);
    RUN_TEST(test_no_more_than_nine_digits_and_two_points);
    return UNITY_END();
}

#include "turned_filter.h"

#include "unity.h"

using namespace radio;
using Place = TurnedFilter::Place;

namespace {

constexpr int kUsb = 2, kCw = 3, kAm = 5, kFsk = 6;
constexpr Place kBand20 = {.band = 5, .vfo = 0};
constexpr FilterReadings kSsb = {.cat_mode = kUsb, .filter = 1, .sh = 9, .sl = 3, .fw_hz = 500, .pitch_hz = 700, .shift_hz = 700,
                                 .notch = 0, .notch_position = 40};

FilterReadings in_mode(int mode) {
    FilterReadings r = kSsb;
    r.cat_mode = mode;
    if (mode == kAm) r.sh = r.sl = 1;
    return r;
}

FilterReadings with(FilterReadings r, int FilterReadings::*field, int value) {
    r.*field = value;
    return r;
}

// The radio stays at these values until the time given
struct Bench {
    TurnedFilter filter;
    uint32_t now = 0;
    Place place = kBand20;

    explicit Bench(const FilterReadings &r) { stay(r, 1500); }
    void stay(const FilterReadings &r, uint32_t ms, bool by_knob = true) {
        for (const uint32_t end = now + ms; now < end; now += 20) filter.set_radio(r, place, by_knob, now);
    }
};

#define EXPECT_TURNED(wanted, bench) \
    TEST_ASSERT_TRUE((bench).filter.control().has_value() && *(bench).filter.control() == FilterControl::wanted)
#define EXPECT_NOTHING(bench) TEST_ASSERT_FALSE((bench).filter.control().has_value())

void test_each_value_of_each_mode() {
    const auto check = [](const FilterReadings &r, int FilterReadings::*field, int value, FilterControl wanted) {
        Bench bench(r);
        EXPECT_NOTHING(bench);
        bench.stay(with(r, field, value), 20);
        TEST_ASSERT_TRUE(bench.filter.control() == wanted);
    };
    for (const int mode : {1, kUsb, 4, kAm}) {
        check(in_mode(mode), &FilterReadings::sl, 2, FilterControl::LowCut);
        check(in_mode(mode), &FilterReadings::sh, 3, FilterControl::HighCut);
    }
    FilterReadings width_shift = kSsb;
    width_shift.width_shift = true;
    check(width_shift, &FilterReadings::sl, 4, FilterControl::Width);
    check(width_shift, &FilterReadings::sh, 8, FilterControl::Shift);
    for (const int mode : {kCw, 7}) {
        check(in_mode(mode), &FilterReadings::fw_hz, 400, FilterControl::Width);
        check(in_mode(mode), &FilterReadings::shift_hz, 750, FilterControl::Shift);
    }
    check(in_mode(kFsk), &FilterReadings::fw_hz, 1000, FilterControl::Width);
    check(with(kSsb, &FilterReadings::notch, 2), &FilterReadings::notch_position, 41, FilterControl::Notch);
}

void test_it_goes_away_two_seconds_after_the_last_step() {
    Bench bench(kSsb);
    bench.stay(with(kSsb, &FilterReadings::sl, 4), 1000);
    bench.stay(with(kSsb, &FilterReadings::sl, 5), 1980);
    EXPECT_TURNED(LowCut, bench);
    bench.stay(with(kSsb, &FilterReadings::sl, 5), 60);
    EXPECT_NOTHING(bench);
}

void test_the_last_one_counts() {
    Bench bench(kSsb);
    FilterReadings r = with(kSsb, &FilterReadings::sl, 4);
    bench.stay(r, 100);
    r.sh = 8;
    bench.stay(r, 100);
    EXPECT_TURNED(HighCut, bench);
}

void test_values_that_mean_nothing_now() {
    Bench bench(kSsb);
    bench.stay(with(kSsb, &FilterReadings::fw_hz, 400), 100);
    EXPECT_NOTHING(bench);
    bench.stay(with(kSsb, &FilterReadings::notch_position, 41), 100);  // The notch is off
    EXPECT_NOTHING(bench);
}

void test_the_first_value_is_no_change() {
    Bench bench(with(kSsb, &FilterReadings::sl, -1));
    bench.stay(kSsb, 100);
    EXPECT_NOTHING(bench);
    bench.stay(with(kSsb, &FilterReadings::sl, 4), 100);
    EXPECT_TURNED(LowCut, bench);
}

// The answers for the other mode come up to a second later
void expect_quiet_after(const FilterReadings &next, Place place = kBand20) {
    Bench bench(kSsb);
    bench.place = place;
    bench.stay(next, 900);
    bench.stay(with(next, &FilterReadings::sl, 5), 60);
    EXPECT_NOTHING(bench);
    bench.stay(with(next, &FilterReadings::sl, 5), 1000);
    EXPECT_NOTHING(bench);
    bench.stay(with(next, &FilterReadings::sl, 6), 60);
    EXPECT_TURNED(LowCut, bench);
}

void test_another_mode_band_or_filter_is_no_knob() {
    expect_quiet_after(in_mode(1));
    expect_quiet_after(with(kSsb, &FilterReadings::filter, 2));
    expect_quiet_after(with(kSsb, &FilterReadings::notch, 2));
    FilterReadings data = kSsb;
    data.data = true;
    expect_quiet_after(data);
    expect_quiet_after(kSsb, {.band = 3, .vfo = 0});
    expect_quiet_after(kSsb, {.band = 5, .vfo = 1});
    expect_quiet_after(kSsb, {.band = 5, .vfo = 2, .memory_channel = 7});
}

void test_what_was_turned_goes_away_with_its_mode() {
    Bench bench(kSsb);
    bench.stay(with(kSsb, &FilterReadings::sl, 4), 100);
    bench.stay(in_mode(kCw), 20);
    EXPECT_NOTHING(bench);
}

void test_two_values_at_once_are_no_knob() {
    Bench bench(kSsb);
    FilterReadings r = kSsb;
    r.sh = 5;
    r.sl = 5;
    bench.stay(r, 100);
    EXPECT_NOTHING(bench);
}

void test_our_own_changes_show_nothing() {
    Bench bench(kSsb);
    FilterReadings r = with(kSsb, &FilterReadings::sl, 4);
    bench.stay(r, 100, false);
    bench.stay(r, 100);
    EXPECT_NOTHING(bench);
    r.sl = 5;
    bench.stay(r, 100);
    EXPECT_TURNED(LowCut, bench);
}

void test_a_touched_one_stays_longer() {
    Bench bench(kSsb);
    bench.filter.touched(FilterControl::HighCut, bench.now);
    bench.stay(kSsb, 4980);
    EXPECT_TURNED(HighCut, bench);
    bench.stay(kSsb, 60);
    EXPECT_NOTHING(bench);
    bench.filter.touched(FilterControl::HighCut, bench.now);
    bench.filter.forget();
    EXPECT_NOTHING(bench);
}

void test_nothing_in_the_first_second() {
    TurnedFilter filter;  // As after a lost link
    constexpr uint32_t kStart = 100'000;
    filter.set_radio(kSsb, kBand20, true, kStart);
    filter.set_radio(with(kSsb, &FilterReadings::sl, 4), kBand20, true, kStart + 900);
    TEST_ASSERT_FALSE(filter.control().has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_each_value_of_each_mode);
    RUN_TEST(test_it_goes_away_two_seconds_after_the_last_step);
    RUN_TEST(test_the_last_one_counts);
    RUN_TEST(test_values_that_mean_nothing_now);
    RUN_TEST(test_the_first_value_is_no_change);
    RUN_TEST(test_another_mode_band_or_filter_is_no_knob);
    RUN_TEST(test_what_was_turned_goes_away_with_its_mode);
    RUN_TEST(test_two_values_at_once_are_no_knob);
    RUN_TEST(test_our_own_changes_show_nothing);
    RUN_TEST(test_a_touched_one_stays_longer);
    RUN_TEST(test_nothing_in_the_first_second);
    return UNITY_END();
}

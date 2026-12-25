#include "transverter_offset.h"

#include "unity.h"

using namespace radio;
using Kind = TransverterOffset::Kind;

namespace {

constexpr uint64_t k116MHz = 116'000'000;

void expect_kind(Kind kind, const TransverterReport &report) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(kind), static_cast<int>(transverter_offset(report).kind));
}

void expect_number(uint32_t number, uint32_t shown_hz, const TransverterOffset &offset) {
    TEST_ASSERT_EQUAL_UINT32(number, number_to_send(shown_hz, offset).value_or(0));
}

void test_who_adds_the_offset() {
    expect_kind(Kind::None, {});
    expect_kind(Kind::None, {.menu_on = true, .xo_hz = k116MHz});
    expect_kind(Kind::ByArci, {.arci_adds = true, .menu_on = true, .xo_hz = k116MHz});
    expect_kind(Kind::ByArci, {.arci_adds = true, .menu_on = true, .display_adds = true, .xo_hz = k116MHz});
    expect_kind(Kind::ByDisplay, {.display_adds = true, .xo_hz = k116MHz});
}

void test_arci_needs_the_menu_and_an_offset() {
    expect_kind(Kind::None, {.arci_adds = true, .menu_on = false, .xo_hz = k116MHz});
    expect_kind(Kind::None, {.arci_adds = true, .menu_on = true, .xo_hz = 0});
    expect_kind(Kind::Unknown, {.arci_adds = true, .xo_hz = k116MHz});
    expect_kind(Kind::Unknown, {.arci_adds = true, .menu_on = true});
}

void test_the_display_adds_nothing_before_it_knows_the_offset() { expect_kind(Kind::None, {.display_adds = true}); }

void test_number_to_send() {
    expect_number(14'195'000, 14'195'000, {});
    expect_number(144'200'000, 144'200'000, {.kind = Kind::ByArci, .hz = k116MHz});
    expect_number(28'200'000, 144'200'000, {.kind = Kind::ByDisplay, .hz = k116MHz});
    expect_number(28'475'500, 475'500, {.kind = Kind::ByDisplay, .minus = true, .hz = 28'000'000});
    expect_number(475'500, 475'500, {.kind = Kind::ByArci, .minus = true, .hz = 28'000'000});
    expect_number(0, 14'195'000, {.kind = Kind::Unknown});
}

void test_edges_of_the_radio() {
    for (const Kind kind : {Kind::ByArci, Kind::ByDisplay}) {
        const TransverterOffset plus = {.kind = kind, .hz = k116MHz};
        TEST_ASSERT_FALSE(number_to_send(14'195'000, plus).has_value());  // Below the offset
        TEST_ASSERT_FALSE(number_to_send(116'029'999, plus).has_value());
        TEST_ASSERT_TRUE(number_to_send(116'030'000, plus).has_value());
        TEST_ASSERT_TRUE(number_to_send(176'000'000, plus).has_value());
        TEST_ASSERT_FALSE(number_to_send(176'000'001, plus).has_value());
        const TransverterOffset minus = {.kind = kind, .minus = true, .hz = 28'000'000};
        TEST_ASSERT_TRUE(number_to_send(32'000'000, minus).has_value());
        TEST_ASSERT_FALSE(number_to_send(32'000'001, minus).has_value());
    }
    TEST_ASSERT_FALSE(number_to_send(29'999, {}).has_value());
    TEST_ASSERT_TRUE(number_to_send(30'000, {}).has_value());
    TEST_ASSERT_TRUE(number_to_send(60'000'000, {}).has_value());
    TEST_ASSERT_FALSE(number_to_send(60'000'001, {}).has_value());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_who_adds_the_offset);
    RUN_TEST(test_arci_needs_the_menu_and_an_offset);
    RUN_TEST(test_the_display_adds_nothing_before_it_knows_the_offset);
    RUN_TEST(test_number_to_send);
    RUN_TEST(test_edges_of_the_radio);
    return UNITY_END();
}

#include <cstdint>

#include "filter_choice_keeper.h"
#include "unity.h"

namespace {

using radio::FilterChoiceKeeper;
using Message = FilterChoiceKeeper::Message;
constexpr uint32_t kInterval = FilterChoiceKeeper::kIntervalMs;

void expect(Message expected, Message message) {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(expected), static_cast<int>(message));
}

void test_nothing_is_sent_while_it_is_off() {
    FilterChoiceKeeper keeper;
    for (uint32_t now = 0; now < 5 * kInterval; now += 1000) expect(Message::None, keeper.next(false, false, now));
}

void test_asks_while_it_is_on() {
    FilterChoiceKeeper keeper;
    const uint32_t start = UINT32_MAX - 1000;  // The clock wraps
    expect(Message::Ask, keeper.next(true, true, start));
    expect(Message::None, keeper.next(true, true, start + kInterval - 1));
    expect(Message::Ask, keeper.next(true, true, start + kInterval));
}

void test_gives_a_forgotten_choice_at_once() {
    FilterChoiceKeeper keeper;
    keeper.next(true, true, 0);
    expect(Message::Restore, keeper.next(true, false, 1000));
    expect(Message::None, keeper.next(true, true, 2000));
    expect(Message::Ask, keeper.next(true, true, 1000 + kInterval));
    expect(Message::Restore, keeper.next(true, false, 2000 + kInterval));
}

void test_also_switches_it_off() {
    FilterChoiceKeeper keeper;
    expect(Message::Restore, keeper.next(false, true, 0));
    expect(Message::None, keeper.next(false, false, 1000));
}

void test_does_not_flood_an_arci_that_does_not_take_it() {
    FilterChoiceKeeper keeper;
    expect(Message::Restore, keeper.next(true, false, 0));
    expect(Message::None, keeper.next(true, false, kInterval - 1));
    expect(Message::Restore, keeper.next(true, false, kInterval));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_is_sent_while_it_is_off);
    RUN_TEST(test_asks_while_it_is_on);
    RUN_TEST(test_gives_a_forgotten_choice_at_once);
    RUN_TEST(test_also_switches_it_off);
    RUN_TEST(test_does_not_flood_an_arci_that_does_not_take_it);
    return UNITY_END();
}

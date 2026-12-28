#include "settings_knob.h"
#include "unity.h"

#include <thread>

namespace {

using radio::KnobEvent;
using radio::KnobQueue;
using radio::KnobSpeed;
using radio::parse_knob_event;
using Kind = radio::KnobEvent::Kind;

void expect(Kind kind, int clicks, const char *text) {
    const KnobEvent event = parse_knob_event(text, 1234);
    TEST_ASSERT_EQUAL_INT_MESSAGE(static_cast<int>(kind), static_cast<int>(event.kind), text);
    TEST_ASSERT_EQUAL_INT_MESSAGE(clicks, event.clicks, text);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kind == Kind::None ? 0 : 1234, event.at_ms, text);
}

void test_messages_of_arci() {
    expect(Kind::Width, 1, "UIKNW+1;");
    expect(Kind::Width, -1, "UIKNW-1;");
    expect(Kind::Shift, 9, "UIKNS+9;");
    expect(Kind::Shift, -2, "UIKNS-2");
    expect(Kind::Push, 0, "UIKNP;");
    expect(Kind::Hold, 0, "UIKNH");
}

void test_other_text_is_no_event() {
    for (const char *text : {"", ";", "UIKN", "UIKN;", "UIKNW;", "UIKNW+;", "UIKNW+0;", "UIKNW1;", "UIKNW+10;", "UIKNX+1;",
                             "UIKNP1;", "UIKNPH;", "UIKNS+1;;", "UIKNS a;", "UIKS020;", "UISN1;", "KNW+1;"}) {
        expect(Kind::None, 0, text);
    }
}

void test_queue_keeps_the_order_and_loses_only_what_does_not_fit() {
    KnobQueue queue;
    TEST_ASSERT_TRUE(queue.take().kind == Kind::None);
    for (int round = 0; round < 3; round++) {  // Over the end of the memory too
        for (uint32_t i = 0; i < KnobQueue::kSize; i++) TEST_ASSERT_TRUE(queue.push({Kind::Width, 1, i}));
        TEST_ASSERT_FALSE(queue.push({Kind::Push, 0, 99}));
        for (uint32_t i = 0; i < KnobQueue::kSize; i++) TEST_ASSERT_EQUAL_UINT32(i, queue.take().at_ms);
        TEST_ASSERT_TRUE(queue.take().kind == Kind::None);
        TEST_ASSERT_TRUE(queue.push({Kind::Hold, 0, 7}));
        TEST_ASSERT_TRUE(queue.take().kind == Kind::Hold);
    }
}

void test_queue_between_two_tasks() {
    constexpr uint32_t kEvents = 100000;
    KnobQueue queue;
    std::thread parser([&queue] {
        for (uint32_t i = 0; i < kEvents; i++) {
            while (!queue.push({Kind::Shift, 1, i})) std::this_thread::yield();
        }
    });
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < kEvents; i++) {
        KnobEvent event;
        while ((event = queue.take()).kind == Kind::None) std::this_thread::yield();
        wrong += event.at_ms != i;
    }
    parser.join();
    TEST_ASSERT_EQUAL_UINT32(0, wrong);
}

void test_fast_turning_counts_for_more() {
    KnobSpeed speed;
    const auto steps = [&speed](int clicks, uint32_t at_ms, Kind kind = Kind::Shift) {
        return speed.steps({kind, static_cast<int8_t>(clicks), at_ms});
    };
    TEST_ASSERT_EQUAL_INT(1, steps(1, 10));  // The first one, also just after the start
    TEST_ASSERT_EQUAL_INT(1, steps(1, 1000));
    TEST_ASSERT_EQUAL_INT(1, steps(1, 1125));
    TEST_ASSERT_EQUAL_INT(2, steps(1, 1249));
    TEST_ASSERT_EQUAL_INT(2, steps(1, 1314));
    TEST_ASSERT_EQUAL_INT(5, steps(1, 1378));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, steps(-1, 1400), "the other way");
    TEST_ASSERT_EQUAL_INT(5, steps(-1, 1420));
    TEST_ASSERT_EQUAL_INT_MESSAGE(1, steps(-1, 1440, Kind::Width), "another row");
    TEST_ASSERT_EQUAL_INT(1, steps(-1, 1460));
    TEST_ASSERT_EQUAL_INT(1, steps(-1, 0xFFFFFFF0u));
    TEST_ASSERT_EQUAL_INT_MESSAGE(5, steps(-1, 5), "the clock starts again");
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_messages_of_arci);
    RUN_TEST(test_other_text_is_no_event);
    RUN_TEST(test_queue_keeps_the_order_and_loses_only_what_does_not_fit);
    RUN_TEST(test_queue_between_two_tasks);
    RUN_TEST(test_fast_turning_counts_for_more);
    return UNITY_END();
}

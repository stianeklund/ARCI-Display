#include "memory_frequency.h"

#include "unity.h"

using radio::MemoryFrequency;

namespace {

void test_nothing_is_known_at_start() { TEST_ASSERT_EQUAL_UINT32(0, MemoryFrequency().hz()); }

void test_follows_the_radio_on_receive() {
    MemoryFrequency memory;
    memory.from_if(145'500'000, 5, false);
    TEST_ASSERT_EQUAL_UINT32(145'500'000, memory.hz());
    memory.from_if(145'525'000, 5, false);
    TEST_ASSERT_EQUAL_UINT32(145'525'000, memory.hz());
    memory.from_if(145'600'000, 6, false);
    TEST_ASSERT_EQUAL_UINT32(145'600'000, memory.hz());
}

// Fault: ARCI answered IF; with the frequency of VFO A, which then stayed on the display
void test_answer_with_vfo_a_while_transmitting_is_not_taken() {
    MemoryFrequency memory;
    memory.from_if(145'500'000, 5, false);
    memory.from_if(145'500'000, 5, true);
    memory.from_if(14'200'000, 5, true);
    TEST_ASSERT_EQUAL_UINT32(145'500'000, memory.hz());
    memory.from_if(145'525'000, 5, false);
    TEST_ASSERT_EQUAL_UINT32(145'525'000, memory.hz());
}

void test_first_frequency_can_come_while_transmitting() {
    MemoryFrequency memory;
    memory.from_if(145'500'000, 5, true);
    TEST_ASSERT_EQUAL_UINT32(145'500'000, memory.hz());
    memory.from_if(145'600'000, 6, true);  // The known one belongs to another channel
    TEST_ASSERT_EQUAL_UINT32(145'600'000, memory.hz());
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_is_known_at_start);
    RUN_TEST(test_follows_the_radio_on_receive);
    RUN_TEST(test_answer_with_vfo_a_while_transmitting_is_not_taken);
    RUN_TEST(test_first_frequency_can_come_while_transmitting);
    return UNITY_END();
}

#include "ptt_gate.h"
#include "unity.h"

void setUp() {}
void tearDown() {}

static void contact_closed_at_start_does_not_key() {
    rrc::PttGate gate;
    TEST_ASSERT_FALSE(gate.set(true));
    TEST_ASSERT_FALSE(gate.active());
    gate.set(false);
    TEST_ASSERT_TRUE(gate.set(true));
    TEST_ASSERT_TRUE(gate.active());
}

static void blocked_contact_must_open_once() {
    rrc::PttGate gate;
    gate.set(false);
    gate.set(true);
    gate.block();
    TEST_ASSERT_FALSE(gate.active());
    TEST_ASSERT_FALSE(gate.set(true));
    gate.set(false);
    TEST_ASSERT_TRUE(gate.set(true));
}

static void blocking_an_open_contact_changes_nothing() {
    rrc::PttGate gate;
    gate.set(false);
    gate.block();
    TEST_ASSERT_TRUE(gate.set(true));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(contact_closed_at_start_does_not_key);
    RUN_TEST(blocked_contact_must_open_once);
    RUN_TEST(blocking_an_open_contact_changes_nothing);
    return UNITY_END();
}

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

// PTT by CAT: a second contact, but one that the release rule forgets
static void the_contact_and_the_request_hold_each_by_itself() {
    rrc::PttGate gate;
    gate.set(false);
    TEST_ASSERT_TRUE(gate.request(true));
    TEST_ASSERT_TRUE(gate.active());
    TEST_ASSERT_TRUE(gate.set(true));
    TEST_ASSERT_TRUE(gate.state().contact && gate.state().cat);
    TEST_ASSERT_TRUE(gate.request(false));
    TEST_ASSERT_TRUE(gate.active());
    gate.request(true);
    TEST_ASSERT_TRUE(gate.set(false));
    TEST_ASSERT_TRUE(gate.active());
    gate.request(false);
    TEST_ASSERT_FALSE(gate.active());
}

static void blocking_forgets_the_request() {
    rrc::PttGate gate;
    TEST_ASSERT_TRUE(gate.request(true));  // Whatever the contact did at the start
    TEST_ASSERT_TRUE(gate.block());
    TEST_ASSERT_FALSE(gate.active());
    TEST_ASSERT_FALSE(gate.block());
    gate.set(false);
    TEST_ASSERT_FALSE(gate.active());
    TEST_ASSERT_TRUE(gate.request(true));
}

static void a_request_keys_beside_a_blocked_contact() {
    rrc::PttGate gate;
    gate.set(true);
    TEST_ASSERT_FALSE(gate.active());
    gate.request(true);
    TEST_ASSERT_TRUE(gate.active());
    TEST_ASSERT_FALSE(gate.state().contact);
    gate.request(false);
    TEST_ASSERT_FALSE(gate.active());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(contact_closed_at_start_does_not_key);
    RUN_TEST(blocked_contact_must_open_once);
    RUN_TEST(blocking_an_open_contact_changes_nothing);
    RUN_TEST(the_contact_and_the_request_hold_each_by_itself);
    RUN_TEST(blocking_forgets_the_request);
    RUN_TEST(a_request_keys_beside_a_blocked_contact);
    return UNITY_END();
}

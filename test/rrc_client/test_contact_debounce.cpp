#include "contact_debounce.h"
#include "unity.h"

using rrc::ContactDebounce;

void setUp() {}
void tearDown() {}

static void closing_and_opening_pass_at_once() {
    ContactDebounce contact;
    TEST_ASSERT_FALSE(contact.update(false));
    TEST_ASSERT_TRUE(contact.update(true));
    for (int i = 0; i < 20; ++i) {
        TEST_ASSERT_TRUE(contact.update(true));
    }
    TEST_ASSERT_FALSE(contact.update(false));
}

static void bounce_is_ignored_for_the_hold_time() {
    ContactDebounce contact;
    contact.update(false);
    TEST_ASSERT_TRUE(contact.update(true));
    for (int i = 1; i < ContactDebounce::kHoldMs; ++i) {
        TEST_ASSERT_TRUE(contact.update(i % 2 == 0));
    }
    // From here the contact follows the pin again
    TEST_ASSERT_FALSE(contact.update(false));
}

static void opening_bounce_is_ignored_too() {
    ContactDebounce contact;
    contact.update(false);
    contact.update(true);
    for (int i = 0; i < 10; ++i) {
        contact.update(true);
    }
    TEST_ASSERT_FALSE(contact.update(false));
    TEST_ASSERT_FALSE(contact.update(true));
    TEST_ASSERT_FALSE(contact.update(false));
}

static void closed_from_the_start_counts_only_after_it_opened() {
    ContactDebounce contact;
    for (int i = 0; i < 20; ++i) {
        TEST_ASSERT_FALSE(contact.update(true));
    }
    TEST_ASSERT_FALSE(contact.update(false));
    TEST_ASSERT_TRUE(contact.update(true));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(closed_from_the_start_counts_only_after_it_opened);
    RUN_TEST(closing_and_opening_pass_at_once);
    RUN_TEST(bounce_is_ignored_for_the_hold_time);
    RUN_TEST(opening_bounce_is_ignored_too);
    return UNITY_END();
}

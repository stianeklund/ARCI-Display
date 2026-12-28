// Before the start check has passed, nothing from here makes the radio transmit
#include "client_test.h"

using rig::contains;
using rig::Rig;

void setUp() {}
void tearDown() {}

namespace {

const rig::Options kNotPassed{.start_check_passed = false};

bool logged(const Rig &rig, const char *text) {
    for (const std::string &line : rig.logs) {
        if (contains(line, text)) {
            return true;
        }
    }
    return false;
}

void cat_tx_before_it_passed_is_dropped() {
    Rig rig(kNotPassed);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.cat("TX;");
    rig.run(2000);
    TEST_ASSERT_FALSE(rig.unit_ptt());
    TEST_ASSERT_FALSE(rig.session.ptt().on());
    TEST_ASSERT_TRUE(logged(rig, "start check"));
    rig.session.allow_transmit();
    rig.run(2000);
    TEST_ASSERT_FALSE(rig.unit_ptt());  // The request is not remembered
    rig.cat("TX;");
    ASSERT_WITHIN_MS(rig, 1000, rig.unit_ptt());
}

void the_ptt_contact_counts_only_after_it_passed_and_was_open() {
    Rig rig(kNotPassed);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.ptt(false);
    rig.ptt(true);
    rig.run(2000);
    TEST_ASSERT_FALSE(rig.unit_ptt());
    rig.session.allow_transmit();
    rig.ptt(true);  // Not yet seen open since it may transmit
    rig.run(2000);
    TEST_ASSERT_FALSE(rig.unit_ptt());
    rig.ptt(false);
    rig.ptt(true);
    ASSERT_WITHIN_MS(rig, 1000, rig.unit_ptt());
}

void keying_before_it_passed_does_not_reach_the_radio() {
    Rig rig(kNotPassed);
    TEST_ASSERT_TRUE(rig.connect_and_wait());
    rig.contacts.straight = true;
    rig.run(500);
    TEST_ASSERT_FALSE(rig.unit_key());
    rig.contacts.straight = false;
    rig.run(500);
    rig.session.allow_transmit();
    rig.contacts.straight = true;
    ASSERT_WITHIN_MS(rig, 1000, rig.unit_key());
    rig.contacts.straight = false;
    ASSERT_WITHIN_MS(rig, 1000, !rig.unit_key());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(cat_tx_before_it_passed_is_dropped);
    RUN_TEST(the_ptt_contact_counts_only_after_it_passed_and_was_open);
    RUN_TEST(keying_before_it_passed_does_not_reach_the_radio);
    return UNITY_END();
}

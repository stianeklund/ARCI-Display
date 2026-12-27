#include <vector>

#include "cw_sequence.h"
#include "unity.h"

using rrc::CwContact;
using rrc::CwEdge;
using rrc::CwSequence;
using rrc::KeyLine;

void setUp() {}
void tearDown() {}

namespace {

// "VVV TEST" is 61 dits and "TEST" 21, with the pause between
void it_is_short() {
    const CwSequence sequence(20);
    TEST_ASSERT_EQUAL_UINT32(48, sequence.key().size());
    TEST_ASSERT_EQUAL_UINT32(0, sequence.key().front().ms);
    TEST_ASSERT_EQUAL_UINT32((61 + 21) * 60 + CwSequence::kPauseMs, sequence.key().back().ms);
    TEST_ASSERT_TRUE(sequence.key().back().ms < 15000);
}

// Each closing has its opening after it, and the times never go back
void every_contact_opens_again() {
    const CwSequence sequence(20);
    bool closed[rrc::kKeyLines] = {};
    uint32_t at = 0;
    for (const CwContact &contact : sequence.contacts()) {
        TEST_ASSERT_TRUE(contact.ms >= at);
        at = contact.ms;
        const auto line = static_cast<size_t>(contact.line);
        TEST_ASSERT_TRUE(closed[line] != contact.closed);
        closed[line] = contact.closed;
    }
    for (const bool is : closed) {
        TEST_ASSERT_FALSE(is);
    }
}

void the_timing_is_measured_from_the_first_edge() {
    const std::vector<CwEdge> ideal = {{0, true}, {60, false}, {120, true}, {300, false}};
    const std::vector<CwEdge> same = {{5000, true}, {5060, false}, {5120, true}, {5300, false}};
    TEST_ASSERT_EQUAL_UINT32(0, rrc::cw_timing(ideal, same).largest_ms);
    TEST_ASSERT_TRUE(rrc::cw_timing(ideal, same).in_order);

    const std::vector<CwEdge> off = {{5000, true}, {5063, false}, {5113, true}};
    TEST_ASSERT_EQUAL_UINT32(7, rrc::cw_timing(ideal, off).largest_ms);
    TEST_ASSERT_TRUE(rrc::cw_timing(ideal, off).in_order);  // A part is in order

    const std::vector<CwEdge> wrong = {{5000, true}, {5060, true}};
    TEST_ASSERT_FALSE(rrc::cw_timing(ideal, wrong).in_order);
    const std::vector<CwEdge> too_many(5, CwEdge{0, true});
    TEST_ASSERT_FALSE(rrc::cw_timing(ideal, too_many).in_order);
    TEST_ASSERT_EQUAL_UINT32(0, rrc::cw_timing(ideal, {}).largest_ms);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(it_is_short);
    RUN_TEST(every_contact_opens_again);
    RUN_TEST(the_timing_is_measured_from_the_first_edge);
    return UNITY_END();
}

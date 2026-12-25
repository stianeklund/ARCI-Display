#include "filter_commands.h"

#include "unity.h"

using namespace radio;

namespace {

void check(const char *expected, FilterCommand command, int value) {
    TEST_ASSERT_EQUAL_STRING(expected, set_command(command, value).data());
}

// As the formats in spec/ts590sg_cat_commands_v3.json: SHP1P1; SLP1P1; FWP1P1P1P1; ISP1P2P2P2P2; BPP1P1P1;
void test_set() {
    check("SH00;", FilterCommand::SH, 0);
    check("SH09;", FilterCommand::SH, 9);
    check("SH13;", FilterCommand::SH, 13);
    check("SL00;", FilterCommand::SL, 0);
    check("SL11;", FilterCommand::SL, 11);
    check("FW0050;", FilterCommand::FW, 50);
    check("FW0500;", FilterCommand::FW, 500);
    check("FW2500;", FilterCommand::FW, 2500);
    check("IS 0300;", FilterCommand::IS, 300);
    check("IS 1000;", FilterCommand::IS, 1000);
    check("BP000;", FilterCommand::BP, 0);
    check("BP040;", FilterCommand::BP, 40);
    check("BP127;", FilterCommand::BP, 127);
}

void test_questions() {
    TEST_ASSERT_EQUAL_STRING("SH;", question(FilterCommand::SH));
    TEST_ASSERT_EQUAL_STRING("SL;", question(FilterCommand::SL));
    TEST_ASSERT_EQUAL_STRING("FW;", question(FilterCommand::FW));
    TEST_ASSERT_EQUAL_STRING("IS;", question(FilterCommand::IS));
    TEST_ASSERT_EQUAL_STRING("BP;", question(FilterCommand::BP));
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_set);
    RUN_TEST(test_questions);
    return UNITY_END();
}

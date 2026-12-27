#include <string>
#include <string_view>

#include "cat_guard.h"
#include "unity.h"

using rrc::CatGuard;

void setUp() {}
void tearDown() {}

namespace {

// What gets through of `text`, given byte by byte as the guard takes it
std::string passed(CatGuard &guard, std::string_view text) {
    std::string out;
    for (const char c : text) {
        const std::span<const uint8_t> command = guard.take(static_cast<uint8_t>(c));
        out.append(command.begin(), command.end());
    }
    return out;
}

std::string passed(std::string_view text) {
    CatGuard guard;
    return passed(guard, text);
}

void commands_that_transmit_are_dropped() {
    for (const char *command : {
             "TX;", "TX0;", "TX1;", "TX2;", "TX9;",                  // Send and tune carrier
             "KY CQ CQ DE TEST            ;", "KY1;", "KY test;",   // CW from text
             "PB1;", "PB2;", "PB3;", "PB4;", "PB5;",                // Play a recorded message
             "CA1;",                                                // CW tune
             "AC111;", "AC001;",                                    // Start the antenna tuner
             "VX1;",                                                // VOX, in CW break-in
             "EX07600001;", "EX076000001;",                         // DATA VOX
         }) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", passed(command).c_str(), command);
    }
}

void their_reading_and_stopping_forms_pass() {
    for (const char *command : {"KY;", "KY0;", "PB;", "PB0;", "CA;", "CA0;", "AC;", "AC110;", "AC000;", "VX;",
                                "VX0;", "EX0760000;", "EX07600000;"}) {
        TEST_ASSERT_EQUAL_STRING(command, passed(command).c_str());
    }
}

void everything_else_passes_unchanged() {
    constexpr const char *text = "ID;FA00014074000;IF;MD2;RX;PS1;RRM1;RRM0;RRM;EX0010000HELLO;FT1;SM0;;RC;";
    TEST_ASSERT_EQUAL_STRING(text, passed(text).c_str());
}

// The radio takes small letters too
void letters_of_either_case_are_the_same_command() {
    TEST_ASSERT_EQUAL_STRING("", passed("tx;Tx0;tX1;ky hello;pb1;vx1;ex07600001;").c_str());
    TEST_ASSERT_EQUAL_STRING("fa;Id;", passed("fa;Id;").c_str());
}

// What is judged is what goes out: bytes the radio might skip over are taken out first
void nothing_hides_a_command() {
    TEST_ASSERT_EQUAL_STRING("FA;", passed("FA;\r\nTX0;").c_str());
    TEST_ASSERT_EQUAL_STRING("ID;", passed(std::string_view{"\0TX;  TX1;\tVX1;ID;", 18}).c_str());
    TEST_ASSERT_EQUAL_STRING("", passed("T\rX0;T\x80X1;").c_str());
    // Not the start of a command at all
    TEST_ASSERT_EQUAL_STRING("", passed("?TX0;1TX;T X0;X;").c_str());
}

void a_command_without_an_end_is_dropped_whole() {
    CatGuard guard;
    const std::string endless(200, 'A');
    TEST_ASSERT_EQUAL_STRING("", passed(guard, endless).c_str());
    TEST_ASSERT_EQUAL_STRING("ID;", passed(guard, "TX0;ID;").c_str());  // Its end ends the dropping
}

void what_was_dropped_can_be_told() {
    CatGuard guard;
    (void)passed(guard, "ID;tx0;FA;");
    TEST_ASSERT_EQUAL(1, guard.dropped());
    TEST_ASSERT_EQUAL_STRING("TX", guard.last_dropped());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(commands_that_transmit_are_dropped);
    RUN_TEST(their_reading_and_stopping_forms_pass);
    RUN_TEST(everything_else_passes_unchanged);
    RUN_TEST(letters_of_either_case_are_the_same_command);
    RUN_TEST(nothing_hides_a_command);
    RUN_TEST(a_command_without_an_end_is_dropped_whole);
    RUN_TEST(what_was_dropped_can_be_told);
    return UNITY_END();
}

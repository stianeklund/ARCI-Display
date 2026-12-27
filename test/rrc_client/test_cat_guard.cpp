#include <string>
#include <string_view>

#include "cat_guard.h"
#include "unity.h"

using rrc::CatGuard;
using rrc::CatJudgement;
using rrc::CatPtt;

void setUp() {}
void tearDown() {}

namespace {

// What came of `text`, given byte by byte as the guard takes it
struct Outcome {
    std::string passed;    // To the radio
    std::string ptt;       // K for a request, R for a release
    std::string dropped;   // The names
};

Outcome judge(CatGuard &guard, std::string_view text) {
    Outcome out;
    for (const char c : text) {
        const CatJudgement judged = guard.take(static_cast<uint8_t>(c));
        out.passed.append(judged.forward.begin(), judged.forward.end());
        if (judged.ptt != CatPtt::kNone) {
            out.ptt += judged.ptt == CatPtt::kRequest ? 'K' : 'R';
        }
        if (judged.dropped != nullptr) {
            out.dropped += judged.dropped;
        }
    }
    return out;
}

Outcome judge(std::string_view text) {
    CatGuard guard;
    return judge(guard, text);
}

std::string passed(std::string_view text) {
    return judge(text).passed;
}

void commands_that_transmit_are_dropped() {
    for (const char *command : {
             "TX1;", "TX2;", "TX9;", "TX00;",                        // Data send and tune carrier
             "KY CQ CQ DE TEST            ;", "KY1;", "KY test;",   // CW from text
             "PB1;", "PB2;", "PB3;", "PB4;", "PB5;",                // Play a recorded message
             "CA1;",                                                // CW tune
             "AC111;", "AC001;",                                    // Start the antenna tuner
             "VX1;",                                                // VOX, in CW break-in
             "EX07600001;", "EX076000001;",                         // DATA VOX
         }) {
        const Outcome out = judge(command);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", out.passed.c_str(), command);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", out.ptt.c_str(), command);
        TEST_ASSERT_EQUAL_MESSAGE(2, out.dropped.size(), command);
    }
}

// PTT by CAT: the radio never gets the command
void send_is_a_request_for_ptt() {
    for (const char *command : {"TX;", "TX0;", "tx;", "Tx0;"}) {
        const Outcome out = judge(command);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", out.passed.c_str(), command);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("K", out.ptt.c_str(), command);
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", out.dropped.c_str(), command);
    }
}

void receive_releases_and_goes_on() {
    for (const char *command : {"RX;", "rx;"}) {
        const Outcome out = judge(command);
        TEST_ASSERT_EQUAL_STRING(command, out.passed.c_str());
        TEST_ASSERT_EQUAL_STRING("R", out.ptt.c_str());
    }
}

void glued_commands_are_judged_one_by_one() {
    const Outcome out = judge("TX;FA;RX;tx0;ID;");
    TEST_ASSERT_EQUAL_STRING("FA;RX;ID;", out.passed.c_str());
    TEST_ASSERT_EQUAL_STRING("KRK", out.ptt.c_str());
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
    TEST_ASSERT_EQUAL_STRING("", judge("?TX0;1TX;T X0;X;").ptt.c_str());
}

void a_command_without_an_end_is_dropped_whole() {
    CatGuard guard;
    const std::string endless(200, 'A');
    TEST_ASSERT_EQUAL_STRING("", judge(guard, endless).passed.c_str());
    TEST_ASSERT_EQUAL_STRING("ID;", judge(guard, "TX0;ID;").passed.c_str());  // Its end ends the dropping
    // Nor is the end of an endless one a request
    TEST_ASSERT_EQUAL_STRING("", judge(guard, "TX" + endless + ";").ptt.c_str());
}

void what_was_dropped_can_be_told() {
    TEST_ASSERT_EQUAL_STRING("KY", judge("ID;ky cq;FA;").dropped.c_str());
    TEST_ASSERT_EQUAL_STRING("??", judge("?;").dropped.c_str());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(commands_that_transmit_are_dropped);
    RUN_TEST(send_is_a_request_for_ptt);
    RUN_TEST(receive_releases_and_goes_on);
    RUN_TEST(glued_commands_are_judged_one_by_one);
    RUN_TEST(their_reading_and_stopping_forms_pass);
    RUN_TEST(everything_else_passes_unchanged);
    RUN_TEST(letters_of_either_case_are_the_same_command);
    RUN_TEST(nothing_hides_a_command);
    RUN_TEST(a_command_without_an_end_is_dropped_whole);
    RUN_TEST(what_was_dropped_can_be_told);
    return UNITY_END();
}

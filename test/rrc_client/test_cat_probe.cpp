#include <string_view>

#include "cat_probe.h"
#include "unity.h"

using rrc::CatProbe;

void setUp() {}
void tearDown() {}

namespace {

constexpr std::string_view kIf = "IF00014074000     +00000000002000000 ;";

void says(CatProbe &probe, std::string_view text, size_t chunk = 1000) {
    while (!text.empty()) {
        const size_t n = text.size() < chunk ? text.size() : chunk;
        probe.answer({reinterpret_cast<const uint8_t *>(text.data()), n});
        text.remove_prefix(n);
    }
}

void expect(const CatProbe &probe, uint32_t asked, uint32_t answered, uint32_t timeouts, uint32_t bad) {
    TEST_ASSERT_EQUAL_UINT32(asked, probe.counts().asked);
    TEST_ASSERT_EQUAL_UINT32(answered, probe.counts().answered);
    TEST_ASSERT_EQUAL_UINT32(timeouts, probe.counts().timeouts);
    TEST_ASSERT_EQUAL_UINT32(bad, probe.counts().bad);
}

void the_questions_take_turns() {
    CatProbe probe;
    for (int round = 0; round < 2; ++round) {
        TEST_ASSERT_TRUE(probe.ask() == "ID;");
        TEST_ASSERT_TRUE(probe.ask() == "FA;");
        TEST_ASSERT_TRUE(probe.ask() == "IF;");
    }
}

void right_answers_in_any_pieces_count() {
    for (const size_t chunk : {1u, 3u, 1000u}) {
        CatProbe probe;
        probe.ask();
        says(probe, "ID021;", chunk);
        probe.ask();
        says(probe, "FA00014074000;", chunk);
        probe.ask();
        says(probe, kIf, chunk);
        expect(probe, 3, 3, 0, 0);
    }
}

void a_question_without_an_answer_times_out() {
    CatProbe probe;
    probe.ask();
    probe.ask();
    probe.ask();
    expect(probe, 3, 0, 2, 0);
    says(probe, kIf);
    probe.ask();
    expect(probe, 4, 1, 2, 0);
}

void wrong_shapes_are_bad() {
    CatProbe probe;
    probe.ask();
    says(probe, "ID02;");
    probe.ask();
    says(probe, "FA0001407400x;");
    probe.ask();
    says(probe, "IF00014074000;");
    probe.ask();
    says(probe, "?;");
    expect(probe, 4, 0, 0, 4);
}

void what_nobody_asked_for_is_ignored() {
    CatProbe probe;
    says(probe, "?;FA00014074000;");
    probe.ask();
    says(probe, "PS1;FA00014074000;RRM00;;");
    says(probe, "ID020;ID020;");
    expect(probe, 1, 1, 0, 0);
}

void an_overlong_message_does_not_hide_the_next() {
    CatProbe probe;
    probe.ask();
    for (int i = 0; i < 100; ++i) {
        says(probe, "ID");
    }
    says(probe, ";ID020;");
    expect(probe, 1, 1, 0, 0);
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(the_questions_take_turns);
    RUN_TEST(right_answers_in_any_pieces_count);
    RUN_TEST(a_question_without_an_answer_times_out);
    RUN_TEST(wrong_shapes_are_bad);
    RUN_TEST(what_nobody_asked_for_is_ignored);
    RUN_TEST(an_overlong_message_does_not_hide_the_next);
    return UNITY_END();
}

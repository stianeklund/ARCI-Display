#include <string_view>

#include "mute_memory.h"
#include "unity.h"

using rrc::MuteMemory;

void setUp() {}
void tearDown() {}

namespace {

std::span<const uint8_t> bytes(std::string_view text) {
    return {reinterpret_cast<const uint8_t *>(text.data()), text.size()};
}

void only_the_units_answer_says_muted() {
    MuteMemory memory;
    memory.from_display(bytes("RRM1;"));
    TEST_ASSERT_FALSE(memory.muted());
    memory.from_unit(bytes("RRM11;"));
    TEST_ASSERT_TRUE(memory.muted());
    memory.from_unit(bytes("RRM00;"));
    TEST_ASSERT_FALSE(memory.muted());
}

// Audio off at the unit is its own business, only the mute is ours to bring back
void audio_off_is_no_mute() {
    MuteMemory memory;
    memory.from_unit(bytes("RRM01;"));
    TEST_ASSERT_FALSE(memory.muted());
}

void the_answer_may_come_in_pieces_among_others() {
    MuteMemory memory;
    memory.from_unit(bytes("ID020;RR"));
    memory.from_unit(bytes("M1"));
    memory.from_unit(bytes("1;FA00014074000;"));
    TEST_ASSERT_TRUE(memory.muted());
}

void other_text_is_not_taken_for_it() {
    MuteMemory memory;
    memory.from_unit(bytes("XRRM11;KY RRM11;RRM111;IF00014074000     +00000000002000000 ;RRM1;"));
    TEST_ASSERT_FALSE(memory.muted());
    memory.from_unit(bytes("RRM11;"));
    TEST_ASSERT_TRUE(memory.muted());
}

void the_display_takes_it_back_without_an_answer() {
    MuteMemory memory;
    memory.from_unit(bytes("RRM11;"));
    memory.from_display(bytes("FA;RR"));
    memory.from_display(bytes("M0;"));
    TEST_ASSERT_FALSE(memory.muted());
}

void restoring_asks_until_it_is_confirmed_or_given_up() {
    MuteMemory memory;
    TEST_ASSERT_FALSE(memory.ask_again());
    memory.from_unit(bytes("RRM11;"));
    memory.restore();
    TEST_ASSERT_TRUE(memory.ask_again());
    memory.from_unit(bytes("RRM00;"));  // An answer about the new call, from before the request arrived
    TEST_ASSERT_TRUE(memory.muted());
    TEST_ASSERT_TRUE(memory.ask_again());
    memory.from_unit(bytes("RRM11;"));
    TEST_ASSERT_FALSE(memory.ask_again());

    memory.restore();
    int asked = 0;
    while (memory.ask_again()) {
        TEST_ASSERT_LESS_THAN(20, ++asked);
    }
    TEST_ASSERT_EQUAL(MuteMemory::kAttempts, asked);
}

void forgetting_ends_the_restore() {
    MuteMemory memory;
    memory.from_unit(bytes("RRM11;"));
    memory.restore();
    memory.forget();
    TEST_ASSERT_FALSE(memory.muted());
    TEST_ASSERT_FALSE(memory.ask_again());
    memory.restore();
    TEST_ASSERT_FALSE(memory.ask_again());
}

}  // namespace

int main() {
    UNITY_BEGIN();
    RUN_TEST(only_the_units_answer_says_muted);
    RUN_TEST(audio_off_is_no_mute);
    RUN_TEST(the_answer_may_come_in_pieces_among_others);
    RUN_TEST(other_text_is_not_taken_for_it);
    RUN_TEST(the_display_takes_it_back_without_an_answer);
    RUN_TEST(restoring_asks_until_it_is_confirmed_or_given_up);
    RUN_TEST(forgetting_ends_the_restore);
    return UNITY_END();
}

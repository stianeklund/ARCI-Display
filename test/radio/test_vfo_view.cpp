#include "vfo_view.h"

#include "unity.h"

using radio::Vfo;
using radio::VfoState;
using radio::VfoView;

namespace {

constexpr VfoState kVfoA = {.a_hz = 14195000, .b_hz = 14200000};

VfoState with_split() {
    VfoState state = kVfoA;
    state.split = true;
    state.transmit = Vfo::B;
    return state;
}

VfoState on_memory(int channel) {
    VfoState state = kVfoA;
    state.receive = state.transmit = Vfo::Memory;
    state.memory_hz = 51810000;
    state.memory_channel = channel;
    return state;
}

void expect(const VfoView &view, char main_vfo, uint32_t main_hz, char second_vfo, uint32_t second_hz) {
    const VfoView::Shown &shown = view.shown();
    TEST_ASSERT_EQUAL_CHAR(main_vfo, shown.main_vfo);
    TEST_ASSERT_EQUAL_UINT32(main_hz, shown.main_hz);
    TEST_ASSERT_EQUAL_CHAR(second_vfo, shown.second_vfo);
    TEST_ASSERT_EQUAL_UINT32(second_hz, shown.second_hz);
}

void expect_name(const VfoView &view, bool known, const char *name) {
    TEST_ASSERT_EQUAL(known, view.shown().memory_name_known);
    TEST_ASSERT_EQUAL_STRING(name, view.shown().memory_name.data());
}

void test_nothing_is_known_at_start() {
    VfoView view;
    expect(view, 'A', 0, 'B', 0);
    TEST_ASSERT_FALSE(view.shown().split);
    TEST_ASSERT_FALSE(view.shown().second_shown);
    TEST_ASSERT_EQUAL_INT(-1, view.shown().memory_channel);
    expect_name(view, false, "");
}

void test_receiving_vfo_is_the_main_one() {
    VfoView view;
    view.set_state(kVfoA);
    expect(view, 'A', 14195000, 'B', 14200000);
    VfoState state = kVfoA;
    state.receive = state.transmit = Vfo::B;
    view.set_state(state);
    expect(view, 'B', 14200000, 'A', 14195000);
}

void test_second_frequency_shows_only_in_split() {
    VfoView view;
    view.set_state(kVfoA);
    TEST_ASSERT_FALSE(view.shown().second_shown);
    view.set_state(with_split());
    TEST_ASSERT_TRUE(view.shown().second_shown);
    TEST_ASSERT_TRUE(view.shown().split);
}

void test_transmit_in_split_swaps_the_frequencies() {
    VfoView view;
    view.set_state(with_split());
    view.set_transmitting(true);
    expect(view, 'B', 14200000, 'A', 14195000);
    view.set_transmitting(false);
    expect(view, 'A', 14195000, 'B', 14200000);
}

void test_transmit_without_split_changes_nothing() {
    VfoView view;
    VfoState state = kVfoA;
    state.transmit = Vfo::B;  // Left over from an earlier split
    view.set_state(state);
    view.set_transmitting(true);
    expect(view, 'A', 14195000, 'B', 14200000);
}

void test_tf_set_shows_the_transmit_frequency_in_split_only() {
    VfoView view;
    VfoState state = with_split();
    state.tf_set = true;
    view.set_state(state);
    expect(view, 'B', 14200000, 'A', 14195000);
    state.split = false;
    view.set_state(state);
    expect(view, 'A', 14195000, 'B', 14200000);
}

void test_impossible_frequency_is_not_taken_over() {
    VfoView view;
    view.set_state(kVfoA);
    for (uint32_t bad : {0u, 29999u, 1000000000u, 4294967295u}) {
        VfoState state = kVfoA;
        state.a_hz = state.b_hz = bad;
        view.set_state(state);
        expect(view, 'A', 14195000, 'B', 14200000);
        state.receive = state.transmit = Vfo::B;  // Each VFO keeps its own last good frequency
        view.set_state(state);
        expect(view, 'B', 14200000, 'A', 14195000);
    }
    for (uint32_t good : {30000u, 432100000u, 999999999u}) {
        VfoState state = kVfoA;
        state.a_hz = good;
        view.set_state(state);
        expect(view, 'A', good, 'B', 14200000);
    }
}

void test_unknown_frequency_leaves_the_shown_one() {
    VfoView view;
    VfoState state = {.a_hz = 14195000};
    view.set_state(state);
    state.receive = state.transmit = Vfo::B;
    view.set_state(state);
    TEST_ASSERT_EQUAL_CHAR('B', view.shown().main_vfo);
    TEST_ASSERT_EQUAL_UINT32(14195000, view.shown().main_hz);
}

void test_memory_channel_with_its_name() {
    VfoView view;
    view.set_state(on_memory(12));
    TEST_ASSERT_EQUAL_CHAR('M', view.shown().main_vfo);
    TEST_ASSERT_EQUAL_UINT32(51810000, view.shown().main_hz);
    TEST_ASSERT_EQUAL_INT(12, view.shown().memory_channel);
    TEST_ASSERT_FALSE(view.shown().second_shown);
    expect_name(view, false, "");
    view.memory_answer(12, "RV48");
    expect_name(view, true, "RV48");
}

void test_channel_without_a_name_is_known() {
    VfoView view;
    view.set_state(on_memory(12));
    view.memory_answer(12, "");
    expect_name(view, true, "");
}

void test_long_name_is_cut_to_what_the_radio_can_have() {
    VfoView view;
    view.set_state(on_memory(12));
    view.memory_answer(12, "123456789ABC");
    expect_name(view, true, "12345678");
}

void test_tuning_a_memory_channel_keeps_its_name() {
    VfoView view;
    VfoState state = on_memory(12);
    view.set_state(state);
    view.memory_answer(12, "RV48");
    state.memory_hz = 51820000;
    view.set_state(state);
    expect_name(view, true, "RV48");
}

void test_late_answer_for_another_channel_is_ignored() {
    VfoView view;
    view.set_state(on_memory(12));
    view.set_state(on_memory(13));
    view.memory_answer(12, "RV48");
    expect_name(view, false, "");
    view.memory_answer(13, "RV50");
    view.memory_answer(12, "RV48");
    expect_name(view, true, "RV50");
}

void test_next_channel_does_not_show_the_name_of_the_last_one() {
    VfoView view;
    view.set_state(on_memory(12));
    view.memory_answer(12, "RV48");
    view.set_state(on_memory(13));
    TEST_ASSERT_EQUAL_INT(13, view.shown().memory_channel);
    expect_name(view, false, "");
}

void test_leaving_memory_mode_drops_the_name() {
    VfoView view;
    view.set_state(on_memory(12));
    view.memory_answer(12, "RV48");
    VfoState state = on_memory(12);
    state.receive = state.transmit = Vfo::A;
    view.set_state(state);
    expect(view, 'A', 14195000, 'B', 14200000);
    TEST_ASSERT_EQUAL_INT(-1, view.shown().memory_channel);
    expect_name(view, false, "");

    view.memory_answer(12, "RV48");  // Late: the radio is on a VFO again
    expect_name(view, false, "");
    view.set_state(on_memory(12));  // The channel may have been given another name meanwhile
    expect_name(view, false, "");
}

void test_split_shows_on_a_memory_channel_without_a_second_frequency() {
    VfoView view;
    VfoState state = on_memory(12);
    state.split = true;
    view.set_state(state);
    TEST_ASSERT_TRUE(view.shown().split);
    TEST_ASSERT_FALSE(view.shown().second_shown);
    view.set_transmitting(true);
    TEST_ASSERT_EQUAL_CHAR('M', view.shown().main_vfo);
}

void test_name_comes_back_after_transmitting_on_a_vfo() {
    VfoView view;
    VfoState state = on_memory(12);
    state.split = true;
    state.transmit = Vfo::A;
    view.set_state(state);
    view.memory_answer(12, "RV48");
    view.set_transmitting(true);
    expect(view, 'A', 14195000, 'B', 14200000);
    TEST_ASSERT_EQUAL_INT(-1, view.shown().memory_channel);
    expect_name(view, false, "");
    view.set_transmitting(false);
    expect_name(view, true, "RV48");
}

void test_impossible_channel_is_not_taken_over() {
    VfoView view;
    view.set_state(on_memory(12));
    view.memory_answer(12, "RV48");
    for (int bad : {-1, 1000}) {
        view.set_state(on_memory(bad));
        TEST_ASSERT_EQUAL_INT(12, view.shown().memory_channel);
        expect_name(view, true, "RV48");
    }
}

void test_memory_mode_before_the_channel_is_known() {
    VfoView view;
    view.set_state(on_memory(-1));
    TEST_ASSERT_EQUAL_CHAR('M', view.shown().main_vfo);
    TEST_ASSERT_EQUAL_INT(-1, view.shown().memory_channel);
    view.memory_answer(-1, "WRONG");
    expect_name(view, false, "");
}

// Fault: the memory frequency was shown as that of the other VFO
void test_memory_frequency_is_not_taken_for_a_vfo() {
    VfoView view;
    VfoState state = on_memory(5);
    state.b_hz = 0;
    view.set_state(state);
    state.receive = Vfo::A;
    state.transmit = Vfo::B;
    state.split = true;
    view.set_state(state);
    expect(view, 'A', 14195000, 'B', 0);
}

void test_impossible_memory_frequency_is_not_taken_over() {
    VfoView view;
    view.set_state(on_memory(5));
    for (const uint32_t hz : {0u, 1'000'000'000u, UINT32_MAX}) {
        VfoState state = on_memory(5);
        state.memory_hz = hz;
        view.set_state(state);
        TEST_ASSERT_EQUAL_UINT32(51810000, view.shown().main_hz);
    }
}

void test_channels_up_to_the_last_one() {
    VfoView view;
    for (const int channel : {0, 99, 103, 119, 299}) {
        view.set_state(on_memory(channel));
        TEST_ASSERT_EQUAL_INT(channel, view.shown().memory_channel);
    }
}

void test_shorter_name_replaces_a_longer_one() {
    VfoView view;
    view.set_state(on_memory(5));
    view.memory_answer(5, "RADIO123");
    view.memory_answer(5, "AB");
    expect_name(view, true, "AB");
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_nothing_is_known_at_start);
    RUN_TEST(test_receiving_vfo_is_the_main_one);
    RUN_TEST(test_second_frequency_shows_only_in_split);
    RUN_TEST(test_transmit_in_split_swaps_the_frequencies);
    RUN_TEST(test_transmit_without_split_changes_nothing);
    RUN_TEST(test_tf_set_shows_the_transmit_frequency_in_split_only);
    RUN_TEST(test_impossible_frequency_is_not_taken_over);
    RUN_TEST(test_unknown_frequency_leaves_the_shown_one);
    RUN_TEST(test_memory_channel_with_its_name);
    RUN_TEST(test_channel_without_a_name_is_known);
    RUN_TEST(test_long_name_is_cut_to_what_the_radio_can_have);
    RUN_TEST(test_tuning_a_memory_channel_keeps_its_name);
    RUN_TEST(test_late_answer_for_another_channel_is_ignored);
    RUN_TEST(test_next_channel_does_not_show_the_name_of_the_last_one);
    RUN_TEST(test_leaving_memory_mode_drops_the_name);
    RUN_TEST(test_split_shows_on_a_memory_channel_without_a_second_frequency);
    RUN_TEST(test_name_comes_back_after_transmitting_on_a_vfo);
    RUN_TEST(test_impossible_channel_is_not_taken_over);
    RUN_TEST(test_memory_mode_before_the_channel_is_known);
    RUN_TEST(test_memory_frequency_is_not_taken_for_a_vfo);
    RUN_TEST(test_impossible_memory_frequency_is_not_taken_over);
    RUN_TEST(test_channels_up_to_the_last_one);
    RUN_TEST(test_shorter_name_replaces_a_longer_one);
    return UNITY_END();
}

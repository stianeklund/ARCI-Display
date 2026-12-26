#include "macro_store.h"

#include <cstring>
#include <string>

#include "unity.h"

using namespace radio;

namespace {

Macro macro(uint8_t id, const char *name, const char *command) {
    Macro result;
    result.id = id;
    std::string_view(name).copy(result.name, kMacroNameMax);
    std::string_view(command).copy(result.command, kMacroCommandMax);
    return result;
}

MacroStore store_with(std::initializer_list<uint8_t> ids) {
    MacroStore store;
    for (const uint8_t id : ids) store.set(macro(id, ("M" + std::to_string(id)).c_str(), "MD2"));
    return store;
}

// What is sent for a macro named A with this typed text
std::string sent(const char *typed) {
    MacroStore store;
    MacroFrame frame;
    TEST_ASSERT_TRUE(store.save(1, "A", typed, frame) == MacroError::None);
    return frame.text;
}

MacroError save_error(const std::string &name, const std::string &typed) {
    MacroStore store;
    MacroFrame frame;
    const MacroError error = store.save(1, name, typed, frame);
    if (error != MacroError::None) {
        TEST_ASSERT_EQUAL_STRING_MESSAGE("", frame.text, "A refused macro must not be sent");
        TEST_ASSERT_NULL_MESSAGE(store.find(1), "A refused macro must not be kept");
    }
    return error;
}

void expect_order(const MacroStore &store, std::initializer_list<uint8_t> ids) {
    const MacroOrder order = store.order();
    TEST_ASSERT_EQUAL_INT(ids.size(), order.count);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ids.begin(), order.ids.data(), ids.size());
}

// How often a key began to do something else while this was done
template <typename Change>
uint32_t key_changes(MacroStore &store, Change change) {
    const uint32_t before = store.key_changes();
    change();
    return store.key_changes() - before;
}

void test_counts_what_changes_on_the_keys() {
    MacroStore store = store_with({1, 2, 3});
    const auto count = [&store](auto change) { return key_changes(store, change); };
    TEST_ASSERT_TRUE(count([&] { store.set_place(2, 1); }) > 0);
    TEST_ASSERT_TRUE(count([&] { store.set_places({3, 1}); }) > 0);
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.set(macro(1, "M1", "MD3")); }) > 0, "the command");
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.set(macro(1, "M1 new", "MD3")); }) > 0, "the name");
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.set(macro(1, "", "")); }) > 0, "deleted at the PC");
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.set(macro(1, "M1", "MD3")); }) > 0, "made at the PC");

    MacroFrame frame;
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.save(1, "M1", "MD1", frame); }) > 0, "changed here");
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.move(1, 4); }) > 0, "moved here");
    TEST_ASSERT_TRUE_MESSAGE(count([&] { store.erase(1); }) > 0, "deleted here");
}

void test_does_not_count_what_stays_the_same_on_the_keys() {
    MacroStore store = store_with({1, 2, 3});
    store.set_places({1, 2});
    MacroFrame frame;
    TEST_ASSERT_EQUAL_UINT32(0, key_changes(store, [&] {
        store.set(macro(1, "M1", "MD2"));
        store.save(1, "M1", "MD2", frame);
        store.set_place(2, 2);
        store.set_places({1, 2});
        store.move(1, 1);
    }));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, key_changes(store, [&] {
        store.set(macro(3, "On no key", "MD5"));
        store.set(macro(4, "New", "MD5"));
        store.erase(3);
    }), "macros on no key");
}

// There were four samples that ARCI knew nothing about
void test_starts_empty() {
    const MacroStore store;
    TEST_ASSERT_EQUAL_INT(0, store.order().count);
    for (int place = 1; place <= kKeyPlaceCount; ++place) TEST_ASSERT_NULL(store.on_place(place));
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, store.free_id(), "ARCI has not said yet which numbers are empty");
    TEST_ASSERT_EQUAL_INT(0, store.place_of(0));
}

void test_keeps_what_arci_answers() {
    MacroStore store;
    store.set_places({2, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0});  // The places come before the macros
    TEST_ASSERT_NULL(store.on_place(1));

    store.set(macro(1, "CQ", "KY CQ"));
    store.set(macro(2, "20M", "FA00014074000|MD2"));
    TEST_ASSERT_EQUAL_STRING("20M", store.on_place(1)->name);
    TEST_ASSERT_EQUAL_STRING("CQ", store.on_place(7)->name);
    TEST_ASSERT_EQUAL_STRING("FA00014074000|MD2", store.find(2)->command);
    TEST_ASSERT_EQUAL_INT(7, store.place_of(1));

    store.set_place(12, 2);
    store.set_place(1, 0);
    TEST_ASSERT_EQUAL_INT(12, store.place_of(2));
    TEST_ASSERT_NULL(store.on_place(1));
}

void test_a_macro_deleted_elsewhere_goes_away() {
    MacroStore store = store_with({1, 2});
    store.set(macro(1, "", ""));
    TEST_ASSERT_NULL(store.find(1));
    expect_order(store, {2});
}

// Otherwise a new macro would take its number and destroy it
void test_a_macro_without_a_name_is_still_there() {
    MacroStore store;
    store.set(macro(1, "", "MD2"));
    store.set(macro(2, "", ""));
    TEST_ASSERT_NOT_NULL(store.find(1));
    TEST_ASSERT_EQUAL_INT(2, store.free_id());
}

// Everything after the first ';' went to the radio as live commands
void test_semicolons_do_not_end_the_frame() {
    TEST_ASSERT_EQUAL_STRING("MXW01,A,FA00014074000|MD2|DA1;", sent("FA00014074000;MD2;DA1;").c_str());
    TEST_ASSERT_EQUAL_STRING("MXW01,A,FA00014074000|MD2|DA1;", sent("FA00014074000|MD2|DA1").c_str());
}

void test_line_ends_and_empty_parts() {
    TEST_ASSERT_EQUAL_STRING("MXW01,A,MD2|DA1;", sent("MD2\r\nDA1\n").c_str());
    TEST_ASSERT_EQUAL_STRING("MXW01,A,MD2|DA1;", sent(";;MD2;; ;DA1;;").c_str());
    TEST_ASSERT_EQUAL_STRING("MXW01,A,;", sent(" ; ").c_str());
}

// ARCI takes "MD2 ;" for a bad command
void test_spaces_around_a_command_are_dropped() {
    TEST_ASSERT_EQUAL_STRING("MXW01,A,MD2|KY CQ, CQ|DA1;", sent("MD2 ; KY CQ, CQ  ; DA1 ").c_str());
}

// ARCI throws a frame away that ends in "?;", so the macro was never saved
void test_question_mark_at_the_end_of_a_command() {
    TEST_ASSERT_EQUAL_STRING("MXW01,A,KY QRZ? ;", sent("KY QRZ?").c_str());
    TEST_ASSERT_EQUAL_STRING("MXW01,A,KY QRZ? |KY WHO? K;", sent("KY QRZ? ;KY WHO? K").c_str());
    TEST_ASSERT_EQUAL_STRING("KY QRZ?;MD3;", command_to_edit(macro(1, "A", "KY QRZ? |MD3")).text);
}

void test_a_saved_macro_can_be_seen_at_once() {
    MacroStore store = store_with({1});
    MacroFrame frame;
    TEST_ASSERT_TRUE(store.save(1, " 30M CW ", "FA00010105000;MD3;", frame) == MacroError::None);
    TEST_ASSERT_EQUAL_STRING("MXW01,30M CW,FA00010105000|MD3;", frame.text);
    TEST_ASSERT_EQUAL_STRING("30M CW", store.find(1)->name);
    TEST_ASSERT_EQUAL_STRING("FA00010105000|MD3", store.find(1)->command);
}

void test_says_why_a_name_is_refused() {
    TEST_ASSERT_TRUE(save_error("", "MD2") == MacroError::NameMissing);
    TEST_ASSERT_TRUE(save_error("   ", "MD2") == MacroError::NameMissing);
    for (const char *name : {"A,B", "A;B", "A|B", ","}) {
        TEST_ASSERT_TRUE_MESSAGE(save_error(name, "MD2") == MacroError::NameCharacter, name);
    }
    TEST_ASSERT_TRUE(save_error(std::string(31, 'N'), "MD2") == MacroError::None);
    TEST_ASSERT_TRUE(save_error(std::string(32, 'N'), "MD2") == MacroError::NameTooLong);
}

// uart_write_message() refuses more than 61 characters, and the macro was lost without a word
void test_says_when_the_texts_do_not_fit_in_one_message() {
    MacroStore store;
    MacroFrame frame;
    const std::string command(52, 'C');
    TEST_ASSERT_TRUE(store.save(1, "A", command + ";", frame) == MacroError::None);
    TEST_ASSERT_EQUAL_INT(61, strlen(frame.text));
    TEST_ASSERT_TRUE(save_error("A", command + "C") == MacroError::TextsTooLong);
    TEST_ASSERT_TRUE(save_error("AB", command) == MacroError::TextsTooLong);
    TEST_ASSERT_TRUE(save_error("A", std::string(500, 'C')) == MacroError::TextsTooLong);
    TEST_ASSERT_TRUE_MESSAGE(save_error("A", std::string(500, ';') + "MD2") == MacroError::None, "Only what is kept counts");
}

void test_refuses_a_number_that_does_not_exist() {
    MacroStore store;
    for (const uint8_t id : {0, 51, 255}) {
        MacroFrame frame;
        TEST_ASSERT_TRUE(store.save(id, "A", "MD2", frame) == MacroError::BadId);
        TEST_ASSERT_EQUAL_STRING("", frame.text);
        store.set(macro(id, "A", "MD2"));
        TEST_ASSERT_NULL(store.find(id));
    }
    TEST_ASSERT_EQUAL_INT(0, store.order().count);
}

void test_a_refused_change_leaves_the_old_macro() {
    MacroStore store = store_with({1});
    MacroFrame frame;
    TEST_ASSERT_TRUE(store.save(1, "A;B", "DA1", frame) == MacroError::NameCharacter);
    TEST_ASSERT_EQUAL_STRING("M1", store.find(1)->name);
    TEST_ASSERT_EQUAL_STRING("MD2", store.find(1)->command);
}

void test_editing_shows_semicolons() {
    TEST_ASSERT_EQUAL_STRING("FA00014074000;MD2;DA1;", command_to_edit(macro(1, "A", "FA00014074000|MD2|DA1")).text);
    TEST_ASSERT_EQUAL_STRING("", command_to_edit(macro(1, "A", "")).text);

    const std::string longest(63, 'C');
    TEST_ASSERT_EQUAL_STRING((longest + ";").c_str(), command_to_edit(macro(1, "A", longest.c_str())).text);
}

void test_editing_without_a_change_sends_the_same_macro() {
    const char *command = "FA00007010000|MD3|KY CQ CQ DE TEST? ";
    TEST_ASSERT_EQUAL_STRING(("MXW01,A," + std::string(command) + ";").c_str(),
                             sent(command_to_edit(macro(1, "A", command)).text).c_str());
}

// It kept running from the old key
void test_moving_a_macro_clears_its_old_key() {
    MacroStore store = store_with({5});
    store.set_place(1, 5);
    const KeyFrames frames = store.move(5, 10);
    TEST_ASSERT_EQUAL_INT(2, frames.count);
    TEST_ASSERT_EQUAL_STRING("MXA1,00;", frames.text[0]);
    TEST_ASSERT_EQUAL_STRING("MXA10,05;", frames.text[1]);
    TEST_ASSERT_NULL(store.on_place(1));
    TEST_ASSERT_EQUAL_INT(5, store.on_place(10)->id);
}

void test_moving_clears_every_key_that_arci_had() {
    MacroStore store = store_with({5, 6});
    store.set_places({5, 6, 5, 0, 0, 0, 0, 0, 0, 0, 0, 5});
    const KeyFrames frames = store.move(5, 3);
    TEST_ASSERT_EQUAL_INT(2, frames.count);
    TEST_ASSERT_EQUAL_STRING("MXA1,00;", frames.text[0]);
    TEST_ASSERT_EQUAL_STRING("MXA12,00;", frames.text[1]);
    TEST_ASSERT_EQUAL_INT(3, store.place_of(5));
    TEST_ASSERT_EQUAL_INT(6, store.on_place(2)->id);
}

void test_all_keys_can_be_cleared_in_one_move() {
    MacroStore store = store_with({5});
    store.set_places({5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5});
    TEST_ASSERT_EQUAL_INT(kKeyPlaceCount, store.move(5, 0).count);
    TEST_ASSERT_EQUAL_INT(0, store.place_of(5));
}

void test_a_macro_replaces_the_one_on_the_key() {
    MacroStore store = store_with({5, 6});
    store.set_place(2, 6);
    const KeyFrames frames = store.move(5, 2);
    TEST_ASSERT_EQUAL_INT(1, frames.count);
    TEST_ASSERT_EQUAL_STRING("MXA2,05;", frames.text[0]);
    TEST_ASSERT_EQUAL_INT(0, store.place_of(6));
    TEST_ASSERT_NOT_NULL(store.find(6));
}

void test_nothing_is_sent_when_nothing_moves() {
    MacroStore store = store_with({5});
    store.set_place(2, 5);
    TEST_ASSERT_EQUAL_INT(0, store.move(5, 2).count);
    TEST_ASSERT_EQUAL_INT(0, store.move(5, 13).count);
    TEST_ASSERT_EQUAL_INT(0, store.move(5, -1).count);
    TEST_ASSERT_EQUAL_INT(0, store.move(9, 3).count);
    TEST_ASSERT_EQUAL_INT(0, store.move(0, 0).count);
    TEST_ASSERT_EQUAL_INT(2, store.place_of(5));
}

void test_deleting_empties_its_keys() {
    MacroStore store = store_with({5, 6});
    store.set_places({5, 6, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0});
    TEST_ASSERT_EQUAL_STRING("MXD05;", store.erase(5).text);  // ARCI empties the keys itself
    TEST_ASSERT_NULL(store.find(5));
    expect_order(store, {6});

    store.set(macro(5, "Next", "MD2"));
    TEST_ASSERT_EQUAL_INT(0, store.place_of(5));
    TEST_ASSERT_EQUAL_STRING("", store.erase(9).text);
}

void test_the_list_goes_by_key_then_number() {
    MacroStore store = store_with({9, 4, 7, 1, 2});
    store.set_places({7, 0, 30, 0, 0, 2, 9, 0, 0, 0, 0, 7});  // 30 is unknown, 7 is there twice
    expect_order(store, {7, 2, 9, 1, 4});
}

// It took the highest number + 1, so one macro with number 50 made NEW useless
void test_a_new_macro_gets_the_first_free_number() {
    MacroStore store = store_with({1, 2, 4, 50});
    for (const uint8_t id : {3, 5, 6}) store.set(macro(id, "", ""));
    TEST_ASSERT_EQUAL_INT(3, store.free_id());
}

void test_fifty_macros_is_full() {
    MacroStore store;
    for (int id = 1; id <= kMacroCount; ++id) store.set(macro(id, "A", "MD2"));
    TEST_ASSERT_EQUAL_INT(kMacroCount, store.order().count);
    TEST_ASSERT_EQUAL_INT(0, store.free_id());
}

void test_bad_places_are_ignored() {
    MacroStore store = store_with({5});
    for (const int place : {-1, 0, 13}) {
        store.set_place(place, 5);
        TEST_ASSERT_NULL(store.on_place(place));
    }
    TEST_ASSERT_EQUAL_INT(0, store.place_of(5));
    store.set_place(1, 200);
    TEST_ASSERT_NULL(store.on_place(1));
}

// Fault: a macro whose answer was lost was overwritten by the next new one
void test_a_number_without_an_answer_is_not_free() {
    MacroStore store;
    store.set(macro(1, "CQ", "KY CQ"));
    TEST_ASSERT_EQUAL_INT(0, store.free_id());
    store.set(macro(3, "", ""));
    TEST_ASSERT_EQUAL_INT(3, store.free_id());
}

void test_a_refused_macro_leaves_nothing_to_send() {
    MacroStore store;
    MacroFrame frame;
    store.save(1, "A", "MD2", frame);
    TEST_ASSERT_TRUE(store.save(2, "A,B", "MD3", frame) == MacroError::NameCharacter);
    TEST_ASSERT_EQUAL_STRING("", frame.text);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_starts_empty);
    RUN_TEST(test_counts_what_changes_on_the_keys);
    RUN_TEST(test_does_not_count_what_stays_the_same_on_the_keys);
    RUN_TEST(test_keeps_what_arci_answers);
    RUN_TEST(test_a_macro_deleted_elsewhere_goes_away);
    RUN_TEST(test_a_macro_without_a_name_is_still_there);
    RUN_TEST(test_semicolons_do_not_end_the_frame);
    RUN_TEST(test_line_ends_and_empty_parts);
    RUN_TEST(test_spaces_around_a_command_are_dropped);
    RUN_TEST(test_question_mark_at_the_end_of_a_command);
    RUN_TEST(test_a_saved_macro_can_be_seen_at_once);
    RUN_TEST(test_says_why_a_name_is_refused);
    RUN_TEST(test_says_when_the_texts_do_not_fit_in_one_message);
    RUN_TEST(test_refuses_a_number_that_does_not_exist);
    RUN_TEST(test_a_refused_change_leaves_the_old_macro);
    RUN_TEST(test_editing_shows_semicolons);
    RUN_TEST(test_editing_without_a_change_sends_the_same_macro);
    RUN_TEST(test_moving_a_macro_clears_its_old_key);
    RUN_TEST(test_moving_clears_every_key_that_arci_had);
    RUN_TEST(test_all_keys_can_be_cleared_in_one_move);
    RUN_TEST(test_a_macro_replaces_the_one_on_the_key);
    RUN_TEST(test_nothing_is_sent_when_nothing_moves);
    RUN_TEST(test_deleting_empties_its_keys);
    RUN_TEST(test_the_list_goes_by_key_then_number);
    RUN_TEST(test_a_new_macro_gets_the_first_free_number);
    RUN_TEST(test_fifty_macros_is_full);
    RUN_TEST(test_bad_places_are_ignored);
    RUN_TEST(test_a_number_without_an_answer_is_not_free);
    RUN_TEST(test_a_refused_macro_leaves_nothing_to_send);
    return UNITY_END();
}

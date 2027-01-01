// The settings on top of the real settings, subjects, macros and main screen, touched as a finger does it.
// The radio, ARCI, the antenna switch and the board are made up (made_up_device).
#include "settings_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <utility>

#include "growth.h"
#include "macro_library.h"
#include "made_up_device.h"
#include "main_screen/top_layout.h"
#include "radio/radio_subjects.h"
#include "radio/section_questions.h"
#include "radio_model.h"
#include "radio_settings.h"
#include "screen.h"
#include "screensaver.h"
#include "settings/macro_keyboard.h"
#include "settings/section_cat.h"
#include "settings/section_display.h"
#include "settings/layout.h"
#include "settings/settings_frame.h"
#include "settings/settings_screen.h"
#include "settings_boot.h"
#include "settings_view_values.h"
#include "ui.h"

namespace {
using Kind = radio::RadioEvent::Kind;
using ui::kWidth;
using ui::Point;
using ui::Section;

int s_failures = 0;
lv_obj_t *s_main = nullptr;

#define CHECK(condition, ...)                          \
    do {                                               \
        if (!(condition)) {                            \
            s_failures++;                              \
            std::printf("FAILED line %d: ", __LINE__); \
            std::printf(__VA_ARGS__);                  \
            std::printf("\n");                         \
        }                                              \
    } while (0)

// ---- Time and touch

void run(uint32_t ms) {
    for (uint32_t done = 0; done < ms; done += 20) {
        sim_run(20);
        device.answer();
    }
}

void finger(bool down, Point at) {
    sim_touch(down, static_cast<int>(std::floor(at.x * ui::kScale)), static_cast<int>(std::floor(at.y * ui::kScale)));
    run(40);
}
void tap(Point at) {
    finger(true, at);
    finger(false, at);
}

// After the time in which something new ignores touch
void later_tap(Point at) {
    run(420);
    tap(at);
}

constexpr float kRight = kWidth - 16, kUnit = 127;
// In the order of the menu of a build without the client
constexpr Section kMenu[] = {Section::Display,  Section::Audio,  Section::Cw,
                             Section::Antennas, Section::Macros, Section::Cat};
constexpr int kSections = static_cast<int>(std::size(kMenu));
static_assert(kSections == ui::kSectionCount - ui::kClientSections);
constexpr float kMenuItem = (480.0f - 56) / kSections;
constexpr float kEditorMiddle = ui::settings_layout::kEditorY + ui::settings_layout::kEditorHeight / 2;
constexpr Point kClose = {150, 28};
constexpr Point kYes = {kWidth / 2 + 160, 320}, kKeepIt = {kWidth / 2 - 160, 320};

Section s_page = Section::Display;  // Where the last touch or the knob went

int place_in_menu(Section section) { return static_cast<int>(std::ranges::find(kMenu, section) - std::begin(kMenu)); }
void tap_gear() { tap({kWidth - 20, 20}); }
void tap_menu(Section section) {
    s_page = section;
    tap({80, 56 + (static_cast<float>(place_in_menu(section)) + 0.5f) * kMenuItem});
}

ui::PageSpec page() { return ui::page_of(s_page, false, false); }
int row_count() { return static_cast<int>(page().rows.size()); }
// The middle of a row in the columns of the open page
Point row_at(int row) {
    using namespace ui::settings_layout;
    const int left = static_cast<int>(page().left);
    const float column = row < left ? 0 : 1, place = static_cast<float>(row < left ? row : row - left);
    const float pitch = row_pitch(std::max(left, row_count() - left));
    return {kContentX + column * (kColumnWidth + kColumnGap) + kColumnWidth / 2,
            kFirstRowY + place * pitch + row_height(pitch) / 2};
}
// Gives a row the editor, by a finger. The points below do that first, and are then in the editor
void choose(int row) { tap(row_at(row)); }

Point option(int row, int number, int count = 2) {
    choose(row);
    return {kRight - (count - number - 0.5f) * kUnit - (count - number - 1) * 4, kEditorMiddle};
}
// The keys of the F-key labels are not all equally wide
Point key_names_option(ui::KeyNamesShown names) {
    const int row = static_cast<int>(ui::DisplayRow::KeyNames);
    const ui::RowSpec &spec = ui::display_page().rows[static_cast<size_t>(row)];
    const ui::OptionWidths widths = ui::option_widths(spec);
    float x = kRight - ui::control_width(spec);
    for (int before = 0; before < static_cast<int>(names); before++) x += widths[static_cast<size_t>(before)] + ui::settings_layout::kKeyGap;
    choose(row);
    return {x + widths[static_cast<size_t>(names)] / 2, kEditorMiddle};
}
// Where a row stands on its page
constexpr int place(ui::DisplayRow row) { return static_cast<int>(row); }
constexpr int place(ui::CatRow row) { return static_cast<int>(row); }
template <typename Row, typename Choice>
Point row_option(Row row, Choice choice, int count = 2) {
    return option(place(row), static_cast<int>(choice), count);
}
Point plus(int row) {
    choose(row);
    return {kRight - 20, kEditorMiddle};
}
Point minus(int row) {
    choose(row);
    return {kRight - 2 * kUnit + 16, kEditorMiddle};
}
// Three short options, which share the width of two
Point short_option(int row, int number) {
    choose(row);
    const float width = (2 * kUnit + 4 - 8) / 3;
    return {kRight - 2 * kUnit - 4 + number * (width + 4) + width / 2, kEditorMiddle};
}
// The rows of the pages that the tests name by number
constexpr int kFmMicRow = 0, kUsbInputRow = 1, kUsbOutputRow = 3;
constexpr int kFilterFollowsRow = 0, kSidetoneRow = 1, kPitchRow = 2;
constexpr int kSmoothingRow = place(ui::DisplayRow::Smoothing);
constexpr int kPeakHoldRow = place(ui::DisplayRow::PeakHold);
constexpr int kPepRow = place(ui::DisplayRow::Pep);
constexpr int kPeakFallRow = place(ui::DisplayRow::PeakFallTime);
constexpr int kRestartRow = place(ui::CatRow::Restart);
Point antenna_key(int number, float height) {
    const float width = (kRight - 232 - 8) / 2;
    return {232 + (number % 2) * (width + 8) + width / 2, 56 + (number / 2) * (height + 8) + height / 2};
}
constexpr float kConnectorHeight = 96, kSwitchHeight = 74, kUseSwitchY = 436;

// ---- State

bool settings_open() { return lv_screen_active() != s_main; }

void open_settings(Section section) {
    if (!settings_open()) tap_gear();
    CHECK(settings_open(), "the gear opens the settings");
    tap_menu(section);
    run(400);
}

void close_settings() {
    if (settings_open()) tap(kClose);
    CHECK(!settings_open(), "CLOSE shows the main screen");
    run(400);
}

std::string take_sent() { return std::exchange(device.sent, {}); }
bool was_sent(const char *command) { return take_sent().find(command) != std::string::npos; }

int object_count() {
    int count = 0;
    // Of all screens
    lv_obj_tree_walk(nullptr, [](lv_obj_t *, void *n) { ++*static_cast<int *>(n); return LV_OBJ_TREE_WALK_NEXT; }, &count);
    return count;
}

// ---- Tests

void test_opening_asks_the_radio() {
    const std::pair<Section, const char *> kQuestions[] = {
        {Section::Cw, radio::kCwQuestions}, {Section::Audio, radio::kAudioQuestions}, {Section::Cat, radio::kCatQuestions},
        {Section::Antennas, radio::kAntennaQuestions}, {Section::Macros, "MXA;"}};
    for (const auto &[section, questions] : kQuestions) {
        open_settings(Section::Display);
        take_sent();
        tap_menu(section);
        run(500);
        CHECK(was_sent(questions), "section %d asks for %s", static_cast<int>(section), questions);
    }
    open_settings(Section::Display);
    run(3000);  // The macros are still being asked
    take_sent();
    run(3000);
    const std::string sent = take_sent();
    CHECK(sent.find("EX") == std::string::npos && sent.find("AN") == std::string::npos, "the display section asks %s", sent.c_str());
    close_settings();
}

// What the main screen shows and how its meters work, both on the page Display
void test_layout_and_meters() {
    const user_settings_t &saved = device.saved;
    open_settings(Section::Display);
    for (const bool on : {true, false, true}) {
        const int before = device.saves;
        tap(row_option(ui::DisplayRow::Filter, on));
        CHECK(saved.solid_filter_graph_enabled == on && lv_subject_get_int(&radio_solid_filter_graph_subject) == on &&
                  device.saves == before + 1, "filter %d", on);
    }
    for (const auto second : {ui::SecondVfoShown::Always, ui::SecondVfoShown::InSplit}) {
        tap(row_option(ui::DisplayRow::SecondVfo, second));
        CHECK(saved.second_vfo_shown == second && lv_subject_get_int(&radio_second_vfo_shown_subject) == static_cast<int>(second),
              "second VFO %d", static_cast<int>(second));
    }
    for (const auto antenna : {ui::AntennaTouch::TouchKey, ui::AntennaTouch::ShowOnly}) {
        tap(row_option(ui::DisplayRow::Antenna, antenna));
        CHECK(saved.antenna_touch == antenna && lv_subject_get_int(&radio_antenna_touch_subject) == static_cast<int>(antenna),
              "antenna %d", static_cast<int>(antenna));
    }
    for (const auto names : {ui::KeyNamesShown::Off, ui::KeyNamesShown::PressAndHold, ui::KeyNamesShown::TouchKey,
                             ui::KeyNamesShown::Press}) {
        tap(key_names_option(names));
        CHECK(saved.key_names_shown == names && lv_subject_get_int(&radio_key_names_shown_subject) == static_cast<int>(names),
              "key names %d", static_cast<int>(names));
    }
    for (const auto meters : {ui::MetersAtTop::OneLarge, ui::MetersAtTop::Three}) {
        tap(row_option(ui::DisplayRow::MetersAtTop, meters));
        CHECK(saved.meters_at_top == meters && lv_subject_get_int(&radio_meters_at_top_subject) == static_cast<int>(meters),
              "meters %d", static_cast<int>(meters));
        if (meters != ui::MetersAtTop::OneLarge) continue;
        for (const auto beside : {ui::BesideFilter::LastTx, ui::BesideFilter::Signal, ui::BesideFilter::LastTx}) {
            tap(row_option(ui::DisplayRow::BesideFilter, beside));
            CHECK(saved.beside_filter == beside && lv_subject_get_int(&radio_beside_filter_subject) == static_cast<int>(beside),
                  "beside the filter %d", static_cast<int>(beside));
        }
    }
    tap(row_option(ui::DisplayRow::BesideFilter, ui::BesideFilter::Signal));
    CHECK(saved.beside_filter == ui::BesideFilter::LastTx, "with three meters there is nothing beside the filter");
    for (const bool on : {false, true}) {
        tap(option(kSmoothingRow, on));
        CHECK(saved.smeter_averaging_enabled == on && lv_subject_get_int(&radio_smeter_averaging_subject) == on, "smoothing %d", on);
        tap(option(kPeakHoldRow, on));
        CHECK(saved.peak_hold_enabled == on && lv_subject_get_int(&radio_peak_hold_enabled_subject) == on, "peak hold %d", on);
    }
    for (const bool on : {true, false}) {
        tap(option(kPepRow, on));
        CHECK(saved.pep_enabled == on && lv_subject_get_int(&radio_pep_enabled_subject) == on, "PEP %d", on);
    }
    choose(kPeakFallRow);
    tap({kRight - 3 * kUnit - 6, kEditorMiddle});
    CHECK(saved.peak_hold_duration_ms == 10 && lv_subject_get_int(&radio_peak_hold_duration_subject) == 10,
          "the shortest fall time is %u", static_cast<unsigned>(saved.peak_hold_duration_ms));
    close_settings();
}

void test_display() {
    const user_settings_t &saved = device.saved;
    open_settings(Section::Display);
    choose(0);
    const float left = kRight - 3 * kUnit - 6, y = kEditorMiddle;
    tap({left, y});
    CHECK(saved.brightness == 13 && device.backlight == 13, "5 %% is %d and %d", saved.brightness, device.backlight);
    finger(true, {left, y});
    for (float x = left; x < kRight - kUnit; x += 10) finger(true, {x, y});
    finger(true, {kRight, y});
    finger(false, {kRight, y});
    CHECK(saved.brightness == 255 && device.backlight == 255, "100 %% is %d and %d", saved.brightness, device.backlight);
    device.backlight = 0;  // While the screen is off
    run(200);
    CHECK(saved.brightness == 255, "a dark screen changes the saved brightness");
    device.backlight = 255;

    const screensaver_timeout_t kTimes[] = {SCREENSAVER_10_MIN, SCREENSAVER_15_MIN, SCREENSAVER_30_MIN, SCREENSAVER_DISABLED};
    for (const screensaver_timeout_t time : kTimes) {
        tap(plus(1));
        CHECK(saved.screensaver_timeout == time && screensaver_get_timeout() == time, "screen off after %d is %d", time, screensaver_get_timeout());
    }
    const bool wake = saved.wake_on_tx_enabled;
    tap(option(2, !wake));
    CHECK(saved.wake_on_tx_enabled == wake, "wake on transmit has no meaning when the screen stays on");
    tap(minus(1));
    for (const bool on : {!wake, wake}) {
        tap(option(2, on));
        screensaver_request_backlight(0);
        run(100);
        device.event(Kind::Tx);
        run(100);
        CHECK(saved.wake_on_tx_enabled == on && (device.backlight != 0) == on, "wake on transmit %d", on);
        device.event(Kind::Rx);
        screensaver_request_wake();
        run(100);
    }
    close_settings();
}

void test_restart() {
    open_settings(Section::Cat);
    device.event(Kind::Tx);
    tap(option(kRestartRow, 1));
    tap(kYes);
    CHECK(device.restarts == 0, "no restart on air");
    device.event(Kind::Rx);
    run(100);
    tap(option(kRestartRow, 1));
    tap(kKeepIt);
    CHECK(device.restarts == 0 && settings_open(), "CANCEL does nothing");
    tap(option(kRestartRow, 1));
    device.save_pending = true;
    tap(kYes);
    run(2000);
    CHECK(device.restarts == 0, "it waits until the settings are in the flash");
    tap(kKeepIt);
    device.save_pending = false;
    run(500);
    CHECK(device.restarts == 0, "CANCEL also works while it waits");
    tap(option(kRestartRow, 1));
    device.save_pending = true;
    tap(kYes);
    device.event(Kind::Tx);
    device.save_pending = false;
    run(500);
    device.event(Kind::Rx);
    run(500);
    CHECK(device.restarts == 0, "no restart when a transmission started in the meantime");
    tap(kYes);  // The question is still there
    run(100);
    CHECK(device.restarts > 0, "then it restarts");
    tap(kKeepIt);  // The display would be gone by now. Here it goes on
    close_settings();
}

// The restart is the display's own: the lock, a radio that is off and a lost ARCI do not stop it
void test_restart_without_the_radio() {
    struct Without {
        const char *what;
        void (*set)(bool);
    };
    constexpr Without kWithout[] = {
        {"with the console locked", [](bool on) { lv_subject_set_int(&radio_lock_subject, on); }},
        {"with the radio off", [](bool on) { device.power = !on; }},
        {"without ARCI", [](bool on) { device.link = !on; }},
    };
    open_settings(Section::Cat);
    for (const Without &without : kWithout) {
        without.set(true);
        sim_run(40'000);
        const int restarts = device.restarts;
        later_tap(option(kRestartRow, 1));
        CHECK(device.restarts == restarts, "it asks first, %s", without.what);
        later_tap(kYes);
        run(2000);
        CHECK(device.restarts > restarts, "no restart %s", without.what);
        tap(kKeepIt);
        without.set(false);
        run(15'000);
    }
    close_settings();
}

void test_radio_values() {
    device.menus = {{6, 5}, {40, 8}, {53, 1}, {71, 5}, {72, 4}, {73, 3}, {74, 2}};
    open_settings(Section::Audio);
    const radio::RadioSetting kLevels[] = {radio::RadioSetting::FmMicGain, radio::RadioSetting::UsbInput,
                                           radio::RadioSetting::Acc2Input, radio::RadioSetting::UsbOutput,
                                           radio::RadioSetting::Acc2Output};
    const int kMenus[] = {53, 71, 73, 72, 74};
    for (int row = 0; row < 5; row++) {
        const int before = device.menus[kMenus[row]];
        tap(plus(row));
        run(1000);
        CHECK(device.menus[kMenus[row]] == before + 1, "level %d is %d", row, device.menus[kMenus[row]]);
        tap(minus(row));
        run(1000);
        CHECK(device.menus[kMenus[row]] == before, "level %d is back", row);
        CHECK(radio_settings().value(kLevels[row]) == before + (row == kFmMicRow ? 1 : 0), "level %d is shown", row);
    }
    // Held: not more than about ten commands a second, and the last value arrives
    device.menus[71] = 0;
    tap_menu(Section::Audio);
    run(500);
    const Point held = plus(kUsbInputRow);
    run(500);
    take_sent();
    finger(true, held);
    run(1000);
    finger(false, held);
    const std::string sent = take_sent();
    CHECK(std::ranges::count(sent, ';') <= 11, "a held key sends %s", sent.c_str());
    run(1500);
    CHECK(device.menus[71] > 3 && radio_settings().value(radio::RadioSetting::UsbInput) == device.menus[71], "held to %d", device.menus[71]);

    // The knob of the radio while the section is open
    sim_refresh_us();
    const auto before = picture();
    lv_subject_set_int(&radio_usb_output_level_subject, 9);
    run(100);
    CHECK(before != picture(), "a new value of the radio is shown");
    lv_subject_set_int(&radio_usb_output_level_subject, 4);
    run(100);
    CHECK(before == picture(), "the old value looks as before");

    tap_menu(Section::Cw);
    run(500);
    tap(plus(kSidetoneRow));
    tap(plus(kPitchRow));
    run(1000);
    CHECK(device.menus[6] == 6 && device.menus[40] == 9, "sidetone %d, pitch %d", device.menus[6], device.menus[40]);
    for (const int on : {1, 0}) {
        tap(option(kFilterFollowsRow, on));
        run(1000);
        CHECK(device.filter_follows == on && device.saved.auto_filter_b_split_cw_enabled == (on == 1), "the filter follows %d", on);
    }
    close_settings();
}

void test_cat() {
    const user_settings_t &saved = device.saved;
    open_settings(Section::Cat);
    const cat_ai_mode_t kModes[] = {AI_MODE_OFF, AI_MODE_ON, AI_MODE_ON_BACKUP};
    for (const int number : {0, 2, 1}) {
        tap(short_option(1, number));
        CHECK(device.ai_mode == kModes[number] && saved.ai_mode == kModes[number], "AI option %d gives %d", number, device.ai_mode);
    }
    device.ai_can_be_sent = false;
    tap(short_option(1, 0));
    CHECK(saved.ai_mode == AI_MODE_ON, "a mode that was not sent is not saved");
    device.ai_can_be_sent = true;
    for (const bool on : {true, false}) {
        tap(option(2, on));
        CHECK(device.polling == on && saved.cat_polling_enabled == on, "polling %d", on);
    }
    for (const int on : {0, 1}) {
        tap(option(3, on));
        run(1000);
        CHECK(device.updates == (on == 1), "updates from ARCI %d", on);
    }

    const auto check_offset = [&](int number, bool by_display, int by_arci) {
        device.frequency_questions = 0;
        tap(short_option(4, number));
        run(1000);
        CHECK(device.offset_by_display == by_display && saved.xvtr_offset_mix_enabled == by_display &&
                  device.offset_by_arci == by_arci, "transverter option %d: display %d, ARCI %d", number,
              device.offset_by_display, device.offset_by_arci);
        CHECK(device.frequency_questions > 0, "transverter option %d asks for the frequencies", number);
    };
    for (const int number : {1, 2, 0, 2, 1, 0}) check_offset(number, number == 1, number == 2);
    close_settings();
}

// It has its updates on then, whatever the display asked for before
void test_arci_starts_again() {
    open_settings(Section::Cat);
    tap(option(3, 0));
    run(1000);
    CHECK(radio_settings().value(radio::RadioSetting::UpdatesFromArci) == 0, "the updates are off");
    tap_menu(Section::Audio);
    device.menus[71] = 7;
    run(12'000);
    CHECK(radio_settings().value(radio::RadioSetting::UsbInput) != 7, "nothing is answered with the updates off");
    device.updates = true;
    run(12'000);
    CHECK(radio_settings().value(radio::RadioSetting::UpdatesFromArci) == 1, "the display knows that the updates are on");
    CHECK(radio_settings().value(radio::RadioSetting::UsbInput) == 7, "the open section is asked again");
    close_settings();
}

// ARCI starts again with the choice off and does not say so. That can be too short for a lost link
void test_arci_forgets_the_filter_choice() {
    run(12'000);  // Everything is asked once more after the test before this one
    take_sent();
    run(12'000);
    const std::string while_off = take_sent();
    CHECK(while_off.find("UIFF") == std::string::npos, "nothing is asked while the choice is off: %s", while_off.c_str());

    open_settings(Section::Cw);
    tap(option(kFilterFollowsRow, 1));
    run(1000);
    close_settings();
    device.filter_follows = 0;
    run(12'000);
    CHECK(device.filter_follows == 1 && lv_subject_get_int(&radio_auto_filter_b_split_cw_subject) == 1,
          "ARCI has the choice again");
    take_sent();
    run(30'000);
    const std::string sent = take_sent();
    CHECK(sent.find("UIFF1;") == std::string::npos, "it is given once: %s", sent.c_str());

    lv_subject_set_int(&radio_lock_subject, 1);
    device.filter_follows = 0;
    run(12'000);
    CHECK(device.filter_follows == 1, "also while the console is locked");
    lv_subject_set_int(&radio_lock_subject, 0);

    device.queue_full = true;
    device.filter_follows = 0;
    run(12'000);
    device.queue_full = false;
    run(12'000);
    CHECK(device.filter_follows == 1, "also when nothing could be sent for a while");

    device.filter_follows = 0;
    device.event(Kind::Tx);
    run(100);
    take_sent();
    run(8000);
    CHECK(!was_sent("UIFF"), "nothing is sent on air, because ARCI may then switch the filter");
    device.event(Kind::Rx);
    run(12'000);
    CHECK(device.filter_follows == 1, "but after it");

    device.link = false;
    sim_run(40'000);
    device.filter_follows = 0;
    device.link = true;
    run(15'000);
    CHECK(device.filter_follows == 1, "after a lost link");

    open_settings(Section::Cw);
    tap(option(kFilterFollowsRow, 0));
    run(12'000);
    CHECK(device.filter_follows == 0 && !device.saved.auto_filter_b_split_cw_enabled, "switched off it stays off");
    close_settings();
    device.filter_follows = 1;
    lv_subject_set_int(&radio_auto_filter_b_split_cw_subject, 1);
    run(2000);
    CHECK(device.filter_follows == 0, "a choice of ARCI that is not ours is switched off");
}

void test_antennas() {
    open_settings(Section::Antennas);
    tap(antenna_key(1, kConnectorHeight));
    run(1000);
    CHECK(device.connector == 1, "ANT 2 of the radio");
    tap(antenna_key(0, kConnectorHeight));
    run(1000);
    CHECK(device.connector == 0, "ANT 1 of the radio");

    tap({kRight - kUnit / 2, kUseSwitchY});
    CHECK(device.switch_used && device.saved.antenna_switch_enabled, "the switch is used");
    device.switch_state(1);
    run(100);
    tap(antenna_key(2, kSwitchHeight));
    CHECK(device.switch_wanted == 0, "a touch right after the keys changed asks for antenna %d", device.switch_wanted);
    run(500);
    tap(antenna_key(2, kSwitchHeight));
    CHECK(device.switch_wanted == 3, "antenna 3 is asked for");
    device.switch_wanted = 0;
    device.switch_state(3);
    run(100);
    for (const int number : {1, 2, 5}) tap(antenna_key(number, kSwitchHeight));
    CHECK(device.switch_wanted == 0, "not available or in use, antenna %d is asked for", device.switch_wanted);

    run(3000);
    const auto before = picture();
    lv_subject_set_int(&radio_antenna_not_switched_subject, 1);
    run(100);
    CHECK(before != picture(), "nothing tells that the antenna is not switched");
    sim_save_png("settings_view_not_switched.png");
    run(3000);
    CHECK(before == picture(), "that message ends");

    device.switch_answers = false;
    run(1500);
    tap(antenna_key(1, kConnectorHeight));
    run(1000);
    CHECK(device.connector == 1 && device.switch_wanted == 0, "ANT 2 of the radio while the switch does not answer");
    sim_save_png("settings_view_switch_without_answer.png");
    tap(antenna_key(0, kConnectorHeight));
    run(1000);
    CHECK(device.connector == 0, "ANT 1 of the radio while the switch does not answer");
    device.switch_answers = true;
    run(1500);
    CHECK(before == picture(), "the antennas of the switch are back");

    device.event(Kind::Tx);
    run(100);
    tap(antenna_key(0, kSwitchHeight));
    tap({kRight - kUnit * 1.5f, kUseSwitchY});
    CHECK(device.switch_wanted == 0 && device.saved.antenna_switch_enabled, "nothing changes on air");
    device.event(Kind::Rx);
    run(100);
    tap({kRight - kUnit * 1.5f, kUseSwitchY});
    CHECK(!device.switch_used && !device.saved.antenna_switch_enabled, "the switch is not used");
    close_settings();
}

void test_locked() {
    open_settings(Section::Audio);
    lv_subject_set_int(&radio_lock_subject, 1);
    run(100);
    take_sent();
    const int level = device.menus[72];
    tap(plus(kUsbOutputRow));
    run(500);
    CHECK(device.menus[72] == level && !was_sent("EX072"), "locked: no level is sent");
    tap_menu(Section::Cat);
    run(300);
    tap(short_option(4, 1));
    run(500);
    CHECK(!device.offset_by_display && device.offset_by_arci == 0, "locked: no offset");
    tap_menu(Section::Display);
    const bool smoothing = device.saved.smeter_averaging_enabled;
    tap(option(kSmoothingRow, !smoothing));
    CHECK(device.saved.smeter_averaging_enabled != smoothing, "locked: the settings of the display work");
    tap(option(kSmoothingRow, smoothing));
    lv_subject_set_int(&radio_lock_subject, 0);
    close_settings();
}

void test_transmit_and_link_lost() {
    open_settings(Section::Cw);
    choose(kSidetoneRow);
    CHECK(state_mark() == ui::StateMark::None, "no mark on receive");
    const auto receive = picture();
    device.event(Kind::Tx);
    run(200);
    CHECK(state_mark() == ui::StateMark::Transmit && receive != picture(), "TX is shown");
    const int sidetone = device.menus[6];
    tap(plus(kSidetoneRow));
    run(1000);
    CHECK(device.menus[6] == sidetone + 1, "the sidetone can be set on air");
    tap(minus(kSidetoneRow));
    run(1000);
    device.event(Kind::Rx);
    run(1500);
    CHECK(receive == picture(), "receive looks as before");

    device.link = false;
    sim_run(40'000);
    CHECK(state_mark() == ui::StateMark::LinkLost && receive != picture(), "the lost link is shown");
    take_sent();
    tap(plus(kSidetoneRow));
    run(500);
    CHECK(!was_sent("EX006"), "nothing is sent without a link");
    tap_menu(Section::Display);
    const bool filled = device.saved.solid_filter_graph_enabled;
    tap(row_option(ui::DisplayRow::Filter, !filled));
    CHECK(device.saved.solid_filter_graph_enabled != filled, "the settings of the display work without a link");
    tap(row_option(ui::DisplayRow::Filter, filled));

    tap_menu(Section::Cw);
    device.menus[6] = 11;
    device.link = true;
    run(4000);
    CHECK(state_mark() == ui::StateMark::None, "the link is back");
    CHECK(radio_settings().value(radio::RadioSetting::Sidetone) == 11, "the section is asked again");

    device.power = false;
    run(3000);
    CHECK(radio_model().link() == radio::LinkMonitor::State::RadioOff && state_mark() == ui::StateMark::None, "the radio is off");
    tap(plus(kSidetoneRow));
    run(500);
    CHECK(device.menus[6] == 11, "a radio that is off gets nothing");
    device.power = true;
    run(4000);
    device.menus[6] = 5;
    close_settings();
}

void type(const char *text) {
    constexpr std::string_view kLetters = "1234567890QWERTYUIOPASDFGHJKL;/-ZXCVBNM.+? ";
    for (; *text != 0; text++) {
        const ui::Rect key = ui::MacroKeyboard::letter_area(static_cast<int>(kLetters.find(*text)));
        tap({key.x + key.w / 2, key.y + key.h / 2});
    }
}
Point key_place(int place) { return {place > 6 ? kRight - 100 : 400, 158 + (place - 1) % 6 * 57.3f}; }

void test_macros() {
    constexpr Point kAllMacros = {420, 78}, kNew = {kRight - 40, 78}, kDelete = {kRight - 332, 28}, kSave = {kRight - 60, 28};
    constexpr Point kName = {300, 94}, kCommand = {kRight - 4, 162}, kEditMacro = {430, 446}, kPlaceBox = {kRight - 20, 94};
    open_settings(Section::Macros);
    run(12'000);  // All 50 are asked, a few at a time
    CHECK(macro_library_store().find(2) != nullptr && macro_library_store().free_id() == 3, "the macros of ARCI are known");

    later_tap(kAllMacros);
    later_tap(kNew);
    later_tap(kName);
    type("CQ DX");
    later_tap(kCommand);
    type("KY CQ DX;");
    later_tap(kPlaceBox);
    later_tap({kWidth * 88 / 905, 364});  // F1 hold
    take_sent();
    later_tap(kSave);
    run(1000);
    const radio::Macro *made = device.macros.find(3);
    CHECK(made != nullptr && std::string(made->name) == "CQ DX" && std::string(made->command) == "KY CQ DX",
          "ARCI has '%s' '%s'", made != nullptr ? made->name : "", made != nullptr ? made->command : "");
    CHECK(device.macros.place_of(3) == 7, "it is on F1 hold, not place %d", device.macros.place_of(3));
    CHECK(macro_library_store().find(3) != nullptr && macro_library_store().place_of(3) == 7, "the display has it too");

    // A change of the PC while the page is open
    later_tap({260, 78});
    run(200);
    const auto before = picture();
    device.set_macro(1, 0, "FT8 20M", "MD2");
    macro_library_post_reply(radio::parse_macro_reply("MXW01,FT8 20M,MD2", 103));
    run(200);
    CHECK(before != picture(), "a change of the PC is shown");

    later_tap(key_place(7));
    later_tap(kEditMacro);
    later_tap(kName);
    type("2");
    later_tap(kSave);
    run(1000);
    CHECK(device.macros.find(3) != nullptr && std::string(device.macros.find(3)->name) == "CQ DX2", "the name is changed");

    later_tap(key_place(7));
    later_tap(kEditMacro);
    later_tap(kDelete);
    later_tap(kKeepIt);
    CHECK(device.macros.find(3) != nullptr, "it is kept");
    later_tap(kDelete);
    device.queue_full = true;
    later_tap(kYes);
    device.queue_full = false;
    run(12'000);
    CHECK(device.macros.find(3) != nullptr && macro_library_store().find(3) != nullptr &&
              macro_library_store().place_of(3) == 7, "ARCI was not told, so the macro is back");
    later_tap(key_place(7));
    later_tap(kEditMacro);
    later_tap(kDelete);
    later_tap(kYes);
    run(1000);
    CHECK(device.macros.find(3) == nullptr && macro_library_store().find(3) == nullptr, "it is deleted at both sides");
    close_settings();
}

// ---- REFRESH on the macros page

constexpr Point kRefresh = {kRight - 144, 78};

// How wide the short message at the right of the header is, to tell one from another
int message_width() {
    const auto all = picture();
    const int right = static_cast<int>(kRight * ui::kScale);
    for (int x = ui::kScreenWidthPx / 2; x < right; x++) {
        for (int y = 0; y < static_cast<int>(48 * ui::kScale); y++) {
            if (all[static_cast<size_t>(y) * ui::kScreenWidthPx + x] != 0) return right - x;
        }
    }
    return 0;
}
bool message_is(const char *text) {
    const float width = ui::text_width(text, ui::TextSize::k20, ui::Weight::Wide) * ui::kScale;
    return std::fabs(static_cast<float>(message_width()) - width) <= 3 * ui::kScale;
}

int count_of(const std::string &all, const std::string &what) {
    int count = 0;
    for (size_t at = all.find(what); at != std::string::npos; at = all.find(what, at + 1)) count++;
    return count;
}

// Until a message is there. How long that took, or 0
uint32_t wait_for_message(uint32_t most_ms) {
    for (uint32_t ms = 20; ms <= most_ms; ms += 20) {
        run(20);
        if (message_width() != 0) return ms;
        CHECK(macro_library_store().find(1) != nullptr && macro_library_store().find(2) != nullptr, "the macros go away");
    }
    return 0;
}

void open_macros() {
    open_settings(Section::Macros);
    for (int i = 0; i < 100; i++) {
        run(50);
        CHECK(message_width() == 0, "opening the page shows a message");
    }
    take_sent();
}

void test_macro_refresh() {
    open_macros();
    for (const Point view : {Point{260, 78}, Point{420, 78}}) {  // F-KEYS and ALL MACROS
        later_tap(view);
        device.set_macro(1, 1, "AT THE PC", "MD2");  // ARCI says nothing about it
        later_tap(kRefresh);
        tap(kRefresh);  // Not a second time
        const uint32_t ms = wait_for_message(5000);
        CHECK(ms > 0 && message_is("UPDATED"), "UPDATED after %u ms, %d wide", static_cast<unsigned>(ms), message_width());
        const std::string sent = take_sent();
        CHECK(count_of(sent, "MXA;") == 1 && count_of(sent, "MXR") == 50, "one refresh sends %s", sent.c_str());
        CHECK(std::string(macro_library_store().find(1)->name) == "AT THE PC", "the change at the PC is not there");
        device.set_macro(1, 1, "20M FT8", "FA00014074000|MD2|DA1");
        run(3000);
        CHECK(message_width() == 0 && take_sent().empty(), "UPDATED stays, or it asks on");
    }

    // An answer lost one time is asked again
    device.macro_answers_lost = "MXR17";
    later_tap(kRefresh);
    run(2000);
    device.macro_answers_lost.clear();
    CHECK(wait_for_message(5000) > 0 && message_is("UPDATED"), "UPDATED after an answer that was lost once");
    run(3000);

    // One that never comes: not complete
    device.macro_answers_lost = "MXR17";
    later_tap(kRefresh);
    CHECK(wait_for_message(8000) > 0 && message_is("NO ANSWER"), "one answer is missing");
    run(3000);

    // None at all. The key works again
    device.macro_answers_lost = "MX";
    later_tap(kRefresh);
    const uint32_t ms = wait_for_message(8000);
    CHECK(ms > 1000 && ms < 4000 && message_is("NO ANSWER"), "NO ANSWER after %u ms", static_cast<unsigned>(ms));
    run(2000);
    device.macro_answers_lost.clear();
    take_sent();
    tap(kRefresh);
    run(400);
    CHECK(was_sent("MXA;"), "REFRESH does nothing after NO ANSWER");
    CHECK(wait_for_message(5000) > 0 && message_is("UPDATED"), "UPDATED when ARCI answers again");
    run(3000);

    // Nothing is said in another section, or after coming back
    later_tap(kRefresh);
    tap_menu(Section::Display);
    run(5000);
    CHECK(message_width() == 0, "the message comes in another section");
    open_macros();

    device.link = false;
    run(30'000);
    take_sent();
    later_tap(kRefresh);
    CHECK(message_is("NO ARCI") && !was_sent("MXA;"), "REFRESH without the link");
    device.link = true;
    run(15'000);
    close_settings();
}

// ARCI answers each question with what it has at that moment, and the answer comes a while later
void test_edits_during_a_refresh() {
    open_macros();
    device.macro_answer_ms = 400;
    for (uint32_t ms = 300; ms <= 1500; ms += 100) {
        device.set_macro(1, 1, "OLD ONE", "MD1");
        device.set_macro(2, 2, "OLD TWO", "MD1");
        device.set_macro(4, 4, "OLD FOUR", "MD1");
        later_tap(kRefresh);
        run(3000);
        later_tap(kRefresh);
        run(ms);
        const std::string at = "after " + std::to_string(ms) + " ms";
        CHECK(macro_library_save(1, "NEW ONE", "MD3;") == radio::MacroError::None, "%s", at.c_str());
        macro_library_move(2, 5);
        macro_library_erase(4);
        run(1000);  // What was on its way is there by now
        for (int i = 0; i < 100; i++) {
            run(50);
            const radio::MacroStore &store = macro_library_store();
            const radio::Macro *one = store.find(1);
            CHECK(one != nullptr && std::string(one->name) == "NEW ONE", "an older answer is back %s", at.c_str());
            CHECK(store.place_of(2) == 5 && store.on_place(2) == nullptr, "an older place is back %s", at.c_str());
            CHECK(store.find(4) == nullptr && store.on_place(4) == nullptr, "a deleted macro is back %s", at.c_str());
        }
        CHECK(std::string(device.macros.find(1)->name) == "NEW ONE" && device.macros.place_of(2) == 5 &&
                  device.macros.find(4) == nullptr, "ARCI has something else %s", at.c_str());
    }
    device.macro_answer_ms = 0;
    device.set_macro(1, 1, "20M FT8", "FA00014074000|MD2|DA1");
    device.macros.set_place(5, 0);
    device.set_macro(2, 2, "CQ CALL", "KY CQ CQ");
    later_tap(kRefresh);
    run(5000);
    close_settings();
}

// ARCI can announce what is changed at a PC
void test_macros_announced_by_arci() {
    open_macros();
    const auto announce = [](const char *text) {
        macro_library_post_reply(radio::parse_macro_reply(text, 103));
        run(100);
    };
    const auto before = picture();
    device.set_macro(1, 1, "80M SSB", "MD1");
    announce("MXR01,80M SSB,MD1;");
    const auto renamed = picture();
    CHECK(renamed != before, "another name is not shown");
    device.macros.set_place(3, 1);
    announce("MXA3,01;");
    const auto placed = picture();
    CHECK(placed != renamed && macro_library_store().on_place(3) != nullptr, "another place is not shown");
    device.macros.erase(1);
    take_sent();
    announce("MXD01;");
    const std::string sent = take_sent();
    CHECK(count_of(sent, "MXR") == 1 && count_of(sent, "MXA;") == 1, "a deleted macro asks %s", sent.c_str());
    CHECK(picture() != placed && macro_library_store().find(1) == nullptr && macro_library_store().on_place(3) == nullptr,
          "a deleted macro stays");
    device.set_macro(1, 1, "20M FT8", "FA00014074000|MD2|DA1");
    announce("MXA1,01;");
    announce("MXR01,20M FT8,FA00014074000|MD2|DA1;");
    CHECK(picture() == before, "all is back");
    close_settings();
}

// Only the first contact of a double tap wakes the display. The second one reaches a key
void test_waking_touch() {
    const auto go_dark = [] {
        screensaver_request_backlight(0);
        run(100);
        CHECK(device.backlight == 0, "the display is dark");
    };
    const auto wake_with = [](Point at) {
        tap(at);
        CHECK(device.backlight != 0, "a touch wakes the display");
    };
    open_settings(Section::Cat);
    const int restarts = device.restarts;
    const Point restart = option(kRestartRow, 1);
    run(100);
    const auto section = picture();
    go_dark();
    wake_with(restart);
    run(100);
    CHECK(section == picture(), "the waking touch reaches the restart key");
    tap(restart);
    CHECK(section != picture(), "the next touch asks about the restart");
    go_dark();
    wake_with(kYes);
    CHECK(section == picture(), "the question closes in the dark");
    tap(kYes);
    run(500);
    CHECK(device.restarts == restarts, "a double tap to wake restarts the display");

    tap(restart);
    device.save_pending = true;
    tap(kYes);
    go_dark();
    device.save_pending = false;
    run(500);
    CHECK(device.restarts == restarts, "it does not restart in the dark");
    wake_with(kYes);

    // The display goes dark under the finger
    tap(restart);
    device.save_pending = true;
    finger(true, kYes);
    screensaver_request_backlight(0);
    finger(true, kYes);
    finger(false, kYes);
    CHECK(device.restarts == restarts && device.backlight == 0, "a finger from before the dark restarts or wakes");
    device.save_pending = false;
    wake_with(kYes);
    open_settings(Section::Audio);
    device.menus[71] = 0;
    tap_menu(Section::Audio);
    const Point held = plus(kUsbInputRow);
    run(500);
    finger(true, held);
    screensaver_request_backlight(0);
    run(100);
    const int level = radio_settings().value(radio::RadioSetting::UsbInput);
    run(2000);
    CHECK(radio_settings().value(radio::RadioSetting::UsbInput) == level, "a held key goes on in the dark, from %d to %d", level,
          radio_settings().value(radio::RadioSetting::UsbInput));
    finger(false, held);
    wake_with(held);
    device.menus[71] = 5;

    open_settings(Section::Antennas);
    const int connector = device.connector;
    take_sent();
    go_dark();
    wake_with(antenna_key(1 - connector, kConnectorHeight));
    run(1000);
    CHECK(device.connector == connector && !was_sent("AN"), "the waking touch changes the antenna");
    close_settings();
}

void test_waking_touch_on_macros() {
    constexpr Point kDelete = {kRight - 332, 28}, kEditMacro = {430, 446};
    const auto go_dark = [] {
        screensaver_request_backlight(0);
        run(100);
    };
    open_settings(Section::Macros);
    run(12'000);
    later_tap(key_place(1));
    later_tap(kEditMacro);
    const auto editor = picture();
    later_tap(kDelete);
    CHECK(editor != picture(), "the question is there");
    go_dark();
    later_tap(kYes);
    CHECK(editor == picture(), "the question closes in the dark, the editor does not");
    later_tap(kYes);
    run(1000);
    CHECK(device.macros.find(1) != nullptr, "a double tap to wake deletes a macro");

    // Deleted on the PC in the dark: the list for F1 comes in place of the editor
    later_tap(kDelete);
    later_tap(kKeepIt);
    go_dark();
    const radio::Macro lost = *device.macros.find(1);
    const int place = device.macros.place_of(1);
    device.macros.erase(1);
    macro_library_post_reply(radio::parse_macro_reply("MXD01", 103));
    run(12'000);  // The display asks for all of them again
    constexpr Point kFirstOfList = {330, 140};
    later_tap(kFirstOfList);
    run(1000);
    CHECK(device.backlight != 0 && editor != picture(), "a touch shows the list");
    CHECK(device.macros.place_of(2) == 2, "the waking touch reaches a key that was made in the dark");
    later_tap(kFirstOfList);
    run(1000);
    CHECK(device.macros.place_of(2) == 1, "the next touch does");
    device.set_macro(2, 2, "CQ CALL", "KY CQ CQ");
    device.set_macro(1, place, lost.name, lost.command);
    close_settings();
}

void test_meters_on_the_main_screen() {
    close_settings();
    run(3000);
    const auto columns = [](float from, float to) {
        const auto all = picture();
        std::vector<uint16_t> part;
        for (int y = 0; y < ui::px(100); y++) {
            for (int x = ui::px(from); x < ui::px(to); x++) part.push_back(all[static_cast<size_t>(y) * ui::kScreenWidthPx + x]);
        }
        return part;
    };
    // Without the clock
    const auto three = columns(200, 500);
    open_settings(Section::Display);
    tap(row_option(ui::DisplayRow::MetersAtTop, ui::MetersAtTop::OneLarge));
    close_settings();
    CHECK(three != columns(200, 500), "one large meter is seen after CLOSE");
    sim_save_png(ui::kWide ? "settings_view_large_1280x720.png" : "settings_view_large_800x480.png");
    tap({ui::top_layout::half::kGearX + 10, 20});
    CHECK(settings_open(), "the gear works in its other place");
    tap(row_option(ui::DisplayRow::MetersAtTop, ui::MetersAtTop::Three));
    close_settings();
    CHECK(three == columns(200, 500), "three meters are back");
}

void test_main_view_stays_current() {
    open_settings(Section::Display);
    lv_subject_set_int(&radio_preamp_subject, 1);
    run(500);
    close_settings();
    const auto shown = picture();
    lv_obj_invalidate(s_main);
    sim_refresh_us();
    CHECK(shown == picture(), "the main screen is drawn completely after CLOSE");
}

void test_idle_draws_nothing() {
    for (int i = 0; i < kSections; i++) {
        open_settings(kMenu[i]);
        run(12'000);
        sim_refresh_us();
        sim_reset_stats();
        run(1000);
        CHECK(sim_stats.pixels == 0, "section %d draws %llu pixels without a change", i,
              static_cast<unsigned long long>(sim_stats.pixels));
        const std::string file = "settings_view_" + std::to_string(i) + (ui::kWide ? "_1280x720.png" : "_800x480.png");
        sim_save_png(file.c_str());
    }
    close_settings();
}

void test_held_close() {
    open_settings(Section::Display);
    take_sent();
    finger(true, kClose);
    CHECK(!settings_open(), "CLOSE acts when it is pressed");
    run(1500);
    finger(true, {kClose.x + 60, 125});  // Over the keys of the main screen
    finger(false, {kClose.x + 60, 125});
    run(300);
    const std::string sent = take_sent();
    CHECK(sent.empty(), "the finger that closed also pressed the main screen: %s", sent.c_str());
    tap_gear();
    CHECK(settings_open(), "the next touch counts again");
    close_settings();
}

// ---- The SHIFT/WIDTH knob of ARCI

using Knob = radio::KnobEvent::Kind;

// Turned slowly, and then the knob rests until the section is open
void knob(Knob kind, int clicks = 0) {
    device.knob.push_back({kind, static_cast<int8_t>(clicks), lv_tick_get()});
    run(300);
}
void width(int clicks) { knob(Knob::Width, clicks); }
void shift(int clicks) { knob(Knob::Shift, clicks); }
void push_knob() { knob(Knob::Push); }
void hold_knob() { knob(Knob::Hold); }

bool is_amber(Point at) {
    const uint16_t pixel = sim_pixels()[static_cast<int>(at.y * ui::kScale) * ui::kScreenWidthPx + static_cast<int>(at.x * ui::kScale)];
    return pixel == lv_color_to_u16(ui::color::kOn);
}
// The place in the menu of the item with the bar, -1 none, 99 more than one
int amber_item() {
    sim_refresh_us();
    int found = -1;
    for (int i = 0; i < kSections; i++) {
        if (is_amber({2, 56 + (static_cast<float>(i) + 0.5f) * kMenuItem})) found = found < 0 ? i : 99;
    }
    return found;
}
int amber_row() {
    sim_refresh_us();
    int found = -1;
    for (int i = 0; i < row_count(); i++) {
        const Point at = row_at(i);
        if (is_amber({at.x - ui::settings_layout::kColumnWidth / 2 + 2, at.y})) found = found < 0 ? i : 99;
    }
    return found;
}
// The bar is at this page in the menu, or at this row, and nowhere else
void expect_knob(Section section, const char *when) {
    s_page = section;
    CHECK(amber_item() == place_in_menu(section), "%s: the bar is at item %d", when, amber_item());
}
void expect_knob(int row, const char *when) {
    CHECK(amber_row() == row && amber_item() == -1, "%s: the bar is at row %d, item %d", when, amber_row(), amber_item());
}

void test_arci_is_told_that_the_settings_are_open() {
    run(5000);
    CHECK(!device.settings_told_open, "closed");
    tap_gear();
    CHECK(device.settings_told_open, "ARCI knows at once");
    const int before = device.settings_told;
    run(10'000);
    const int times = device.settings_told - before;
    CHECK(times >= 4 && times <= 6, "told %d times in 10 s", times);
    screensaver_request_backlight(0);
    run(6000);
    CHECK(device.settings_told > before + times, "also in the dark, where the knob wakes the display");
    screensaver_request_wake();
    run(100);
    tap(kClose);
    CHECK(!device.settings_told_open, "ARCI knows that they are closed");
    const int closed = device.settings_told;
    run(5000);
    CHECK(device.settings_told == closed, "nothing is told while they are closed");
}

void test_knob_in_the_menu() {
    open_settings(Section::Display);
    close_settings();
    device.knob.push_back({Knob::Hold, 0, lv_tick_get()});  // Late, from the last time
    tap_gear();
    run(300);
    CHECK(settings_open(), "an old event does nothing");
    expect_knob(Section::Display, "opened");
    take_sent();
    for (int i = 1; i <= kSections; i++) {
        width(1);
        expect_knob(kMenu[i % kSections], "to the right");
    }
    width(-1);
    expect_knob(Section::Cat, "to the left from the first one");
    width(1);
    shift(1);
    expect_knob(Section::Display, "SHIFT does nothing in the menu");

    // Only the page where it rests is opened, but the bar moves at once
    tap_menu(Section::Audio);
    choose(kUsbInputRow);
    tap_menu(Section::Cw);
    run(3000);
    take_sent();
    for (int i = 1; i <= 5; i++) {
        device.knob.push_back({Knob::Width, 1, lv_tick_get()});
        run(60);
        const int place = (place_in_menu(Section::Cw) + i) % kSections;
        CHECK(amber_item() == place, "the bar follows, %d", amber_item());
    }
    CHECK(take_sent().find("EX") == std::string::npos, "nothing is asked for a page that is passed");
    run(300);
    CHECK(was_sent(radio::kAudioQuestions), "the audio levels are asked");

    // Pushed before the page is open. It enters at the row chosen there last
    const int level = device.menus[71];
    width(-5);
    take_sent();
    device.knob.push_back({Knob::Width, 5, lv_tick_get()});
    device.knob.push_back({Knob::Push, 0, lv_tick_get()});
    device.knob.push_back({Knob::Shift, 1, lv_tick_get()});
    run(1000);
    s_page = Section::Audio;
    expect_knob(kUsbInputRow, "a push opens the page at its remembered row");
    CHECK(device.menus[71] == level + 1, "and SHIFT changes it");
    shift(-1);
    run(1000);
    hold_knob();
    expect_knob(Section::Audio, "back");
    CHECK(settings_open(), "the first hold only goes back");
    hold_knob();
    CHECK(!settings_open() && !device.settings_told_open, "the second one closes");
    run(400);
    tap_gear();
    CHECK(settings_open(), "touch works after that");
    close_settings();
}

// Restarts and the next openings: the page and the row of each page that were used last
void test_memory() {
    open_settings(Section::Cw);
    choose(kPitchRow);
    tap_menu(Section::Cat);
    choose(4);
    const auto cat = picture();
    tap_menu(Section::Antennas);
    tap_menu(Section::Cw);
    const auto cw = picture();
    tap_menu(Section::Cat);
    CHECK(cat == picture(), "CAT comes back with its row");
    tap_menu(Section::Cw);
    CHECK(cw == picture(), "and CW with its own");
    close_settings();
    tap_gear();
    run(400);
    CHECK(cw == picture(), "the settings open on the page used last, at its row");
    push_knob();
    expect_knob(kPitchRow, "where the knob enters");
    hold_knob();
    close_settings();
}

// WIDTH goes through both columns of every page, over all rows, and round at the ends
void test_knob_through_all_rows() {
    for (const Section section : kMenu) {
        if (ui::page_of(section, false, false).rows.empty()) continue;
        open_settings(section);
        push_knob();
        choose(0);
        for (int i = 1; i <= row_count(); i++) {
            width(1);
            expect_knob(i % row_count(), "to the right");
        }
        width(-1);
        expect_knob(row_count() - 1, "to the left from the first one");
        hold_knob();
        close_settings();
    }
}

// A row of Display that says what the main screen shows: the knob changes it like any other row
void test_knob_in_the_screen_rows() {
    const user_settings_t &saved = device.saved;
    open_settings(Section::Display);
    constexpr int kFilterRow = place(ui::DisplayRow::Filter);
    choose(kFilterRow);
    push_knob();
    expect_knob(kFilterRow, "the chosen row");
    const bool solid = saved.solid_filter_graph_enabled;
    shift(1);
    CHECK(saved.solid_filter_graph_enabled != solid, "SHIFT changes the filter style");
    shift(1);
    CHECK(saved.solid_filter_graph_enabled == solid, "and back");
    hold_knob();
    close_settings();
}

void test_knob_in_the_rows() {
    const user_settings_t &saved = device.saved;
    const bool smoothing = saved.smeter_averaging_enabled, peak = saved.peak_hold_enabled;
    open_settings(Section::Display);
    choose(kSmoothingRow);
    push_knob();
    expect_knob(kSmoothingRow, "the chosen row");
    for (const int clicks : {1, 1, -1, -1}) {
        const bool before = saved.smeter_averaging_enabled;
        shift(clicks);
        CHECK(saved.smeter_averaging_enabled != before, "OFF and ON to both sides, %d", clicks);
    }
    CHECK(saved.smeter_averaging_enabled == smoothing, "as before");
    push_knob();
    CHECK(saved.smeter_averaging_enabled == smoothing, "a push is only for keys that do something");
    expect_knob(kSmoothingRow, "after the push");

    // Two rows need the peak hold. The knob stops at them too, only the editor tells why they are dim
    if (saved.peak_hold_enabled) tap(option(kPeakHoldRow, 0));
    choose(kPeakHoldRow);
    expect_knob(kPeakHoldRow, "it goes to the row that is touched");
    width(1);
    expect_knob(kPepRow, "a row without meaning");
    const bool pep = saved.pep_enabled;
    shift(1);
    CHECK(saved.pep_enabled == pep, "which SHIFT leaves alone");
    width(1);
    expect_knob(kPeakFallRow, "and the next one");
    width(1);
    expect_knob(0, "from the last to the first");
    width(-1);
    expect_knob(kPeakFallRow, "and back");
    width(-2);
    shift(1);
    CHECK(saved.peak_hold_enabled, "peak hold on");
    width(2);
    expect_knob(kPeakFallRow, "now it has a meaning");
    sim_save_png(ui::kWide ? "settings_view_knob_row_1280x720.png" : "settings_view_knob_row_800x480.png");

    // A long range: it stops at both ends, and fast turning goes further
    const auto fall = [] { return static_cast<int>(device.saved.peak_hold_duration_ms); };
    const auto shift_fast = [](int clicks, int times, uint32_t apart_ms) {
        for (int i = 0; i < times; i++) {
            device.knob.push_back({Knob::Shift, static_cast<int8_t>(clicks), lv_tick_get()});
            run(apart_ms);
        }
        run(300);
    };
    tap({kRight - 3 * kUnit - 6, kEditorMiddle});
    CHECK(fall() == 10, "the shortest");
    shift(-1);
    CHECK(fall() == 10, "it does not go on at the other end");
    shift(1);
    CHECK(fall() == 20, "one step, %d", fall());
    shift_fast(1, 3, 100);
    CHECK(fall() == 70, "10, 20 and 20 more, %d", fall());
    shift_fast(1, 3, 40);
    CHECK(fall() == 180, "10, 50 and 50 more, %d", fall());
    shift_fast(9, 4, 40);
    CHECK(fall() == 1000, "the longest, %d", fall());
    shift(1);
    CHECK(fall() == 1000, "and it stays there");

    shift(-9);
    width(-2);
    if (!peak) shift(1);
    if (saved.peak_hold_enabled != peak) tap(option(kPeakHoldRow, peak));
    tap_menu(Section::Audio);
    run(300);
    expect_knob(Section::Audio, "a touch in the menu takes the bar there");
    tap_menu(Section::Display);
    run(300);

    push_knob();
    choose(1);
    const screensaver_timeout_t time = saved.screensaver_timeout;
    CHECK(time == SCREENSAVER_5_MIN || time == SCREENSAVER_30_MIN, "the first time or the last but one, %d", time);
    while (saved.screensaver_timeout != SCREENSAVER_5_MIN) shift(-1);
    shift(-1);
    CHECK(saved.screensaver_timeout == SCREENSAVER_DISABLED, "a list goes on at the end");
    shift(1);
    CHECK(saved.screensaver_timeout == SCREENSAVER_5_MIN, "and at the start");
    while (saved.screensaver_timeout != time) shift(1);
    close_settings();
}

void test_knob_changes_the_radio() {
    device.menus = {{6, 5}, {40, 8}, {53, 1}, {71, 5}, {72, 4}, {73, 3}, {74, 2}};
    open_settings(Section::Cw);
    choose(kSidetoneRow);
    run(1000);
    push_knob();
    shift(2);
    run(1000);
    CHECK(device.menus[6] == 7, "the sidetone is %d", device.menus[6]);
    shift(-9);
    run(1000);
    CHECK(device.menus[6] == 0, "Off is the end, %d", device.menus[6]);
    width(1);
    shift(-1);
    run(1000);
    CHECK(device.menus[40] == 7, "the pitch is %d", device.menus[40]);
    width(1);
    const int follows = device.filter_follows;
    shift(1);
    run(500);
    CHECK(device.filter_follows != follows, "the filter follows");
    shift(1);
    run(500);

    // Without a finger, a refused change tells why
    lv_subject_set_int(&radio_lock_subject, 1);
    run(100);
    take_sent();
    const auto before = picture();
    shift(1);
    CHECK(before != picture() && device.filter_follows == follows && !was_sent("UIFF"), "locked: LOCKED is shown");
    width(1);
    shift(1);
    CHECK(device.menus[6] == 0, "locked: no level");
    lv_subject_set_int(&radio_lock_subject, 0);

    // A finger on the control takes the bar out of the menu
    choose(kSidetoneRow);
    hold_knob();
    expect_knob(Section::Cw, "back in the menu");
    tap({kRight - 20, kEditorMiddle});
    expect_knob(kSidetoneRow, "a finger on the plus key");

    hold_knob();
    width(3);
    run(1000);
    s_page = Section::Cat;
    push_knob();
    choose(1);
    width(-1);
    expect_knob(0, "CAT: also at the row that is only text");
    const cat_ai_mode_t mode = device.ai_mode;
    shift(1);
    push_knob();
    CHECK(device.ai_mode == mode, "which nothing changes");
    width(-1);
    expect_knob(kRestartRow, "round to the other column");
    width(-1);
    expect_knob(4, "and on to the row above");
    for (const auto &[by_arci, by_display] : {std::pair(1, false), std::pair(0, true), std::pair(0, false)}) {
        shift(-1);
        run(1000);
        CHECK(device.offset_by_arci == by_arci && device.offset_by_display == by_display, "offset by ARCI %d, by the display %d",
              device.offset_by_arci, device.offset_by_display);
    }
    width(-1);
    shift(1);
    run(500);
    CHECK(!device.updates, "the updates of ARCI are off");
    shift(1);
    run(500);
    CHECK(device.updates, "and the knob can switch them on again");
    device.menus = {{6, 5}, {40, 8}, {53, 1}, {71, 5}, {72, 4}, {73, 3}, {74, 2}};
    close_settings();
}

void test_knob_and_the_restart() {
    open_settings(Section::Cat);
    const int restarts = device.restarts;
    push_knob();
    choose(0);
    width(kRestartRow);
    expect_knob(kRestartRow, "the restart");
    const auto section = picture();
    shift(1);
    CHECK(section == picture(), "SHIFT does not restart");
    push_knob();
    const auto question = picture();
    CHECK(section != question, "a push asks");
    sim_save_png(ui::kWide ? "settings_view_knob_question_1280x720.png" : "settings_view_knob_question_800x480.png");
    push_knob();
    CHECK(section == picture() && device.restarts == restarts, "it starts at CANCEL");
    push_knob();
    width(1);
    CHECK(question != picture(), "the bar goes to RESTART");
    shift(1);
    CHECK(question == picture(), "and back");
    hold_knob();
    CHECK(section == picture() && device.restarts == restarts, "holding it is CANCEL too");

    tap(option(kRestartRow, 1));  // Asked by a finger: nothing is marked yet
    push_knob();
    CHECK(question == picture() && device.restarts == restarts, "the first push only marks CANCEL");
    width(1);
    push_knob();
    CHECK(device.restarts > restarts, "RESTART");
    push_knob();
    tap(kKeepIt);
    close_settings();
}

void test_knob_wakes_the_display() {
    open_settings(Section::Display);
    push_knob();
    const auto section = picture();
    for (const auto &[kind, clicks] : {std::pair(Knob::Shift, 1), std::pair(Knob::Width, 1), std::pair(Knob::Push, 0), std::pair(Knob::Hold, 0)}) {
        screensaver_request_backlight(0);
        run(100);
        CHECK(device.backlight == 0, "the display is dark");
        knob(kind, clicks);
        CHECK(device.backlight != 0, "the knob wakes the display");
        CHECK(section == picture(), "and does nothing else, %d", static_cast<int>(kind));
    }
    lv_display_t *display = lv_display_get_default();
    run(1000);
    const uint32_t idle = lv_display_get_inactive_time(display);
    width(1);
    CHECK(idle >= 1000 && lv_display_get_inactive_time(display) < 400, "turning keeps the display on");
    close_settings();
}

// What needs a finger is left alone
void test_knob_and_pages_for_touch() {
    for (const Section section : {Section::Antennas, Section::Macros}) {
        open_settings(section);
        run(12'000);  // All macros are asked
        const auto page = picture();
        push_knob();
        CHECK(page != picture(), "section %d tells that it is for touch", static_cast<int>(section));
        run(2000);
        CHECK(page == picture(), "section %d is as before", static_cast<int>(section));
    }
    later_tap({420, 78});          // All macros
    later_tap({kRight - 40, 78});  // A new one
    run(2000);
    const auto editor = picture();
    width(1);
    hold_knob();
    hold_knob();
    CHECK(settings_open() && editor != picture(), "a text that is being typed says that it is for touch");
    run(2000);
    CHECK(editor == picture(), "and it is still there");
    later_tap({kRight - 192, 28});  // CANCEL
    width(1);
    expect_knob(Section::Cat, "the knob leaves the macros");
    close_settings();
}

void test_no_growth() {
    const auto once = [](int round) {
        tap_gear();
        for (int i = 0; i < kSections; i++) tap_menu(kMenu[(i + round) % kSections]);
        if (round % 3 == 0) {
            tap_menu(Section::Cat);
            tap(option(kRestartRow, 1));  // The question
            tap(kKeepIt);
        }
        lv_subject_set_int(&radio_lock_subject, round % 2);
        if (round % 2 == 1) {
            tap_menu(Section::Audio);
            tap(plus(kUsbInputRow));  // Closes while the short message is shown
        }
        tap(kClose);
        CHECK(!settings_open(), "round %d: closed", round);
    };
    const auto settle = [] {
        lv_subject_set_int(&radio_lock_subject, 0);
        run(15'000);
        device.sent = {};
        device.sent.shrink_to_fit();
    };
    for (int round = 0; round < 4; round++) once(round);
    settle();
    const int objects = object_count(), timers = timer_count();
    const size_t heap = heap_used();
    for (int round = 0; round < 50; round++) once(round);
    settle();
    CHECK(object_count() == objects, "%d objects are left behind", object_count() - objects);
    CHECK(timer_count() == timers, "%d timers are left behind", timer_count() - timers);
    CHECK(heap_used() <= heap + 1024, "%lld bytes are left behind", static_cast<long long>(heap_used()) - static_cast<long long>(heap));
    std::printf("50 times open and closed: %lld bytes\n", static_cast<long long>(heap_used()) - static_cast<long long>(heap));

    tap_gear();
    std::printf("The settings use %lld bytes\n", static_cast<long long>(heap_used()) - static_cast<long long>(heap));
    settings_view_open();
    CHECK(settings_open(), "opening twice does nothing");
    tap(kClose);
    tap_gear();
    CHECK(settings_open(), "open again at once");
    close_settings();
}
}  // namespace

int main() {
    start_display();
    CHECK(radio_subjects_init() == ESP_OK, "the subjects");
    device.saved = {.ai_mode = AI_MODE_ON, .smeter_averaging_enabled = true, .wake_on_tx_enabled = true,
                    .meters_at_top = ui::MetersAtTop::Three, .key_names_shown = ui::KeyNamesShown::Press,
                    .brightness = 200, .screensaver_timeout = SCREENSAVER_5_MIN};
    device.set_macro(1, 1, "20M FT8", "FA00014074000|MD2|DA1");
    device.set_macro(2, 2, "CQ CALL", "KY CQ CQ");
    device.switch_state(0);
    ui_init();
    CHECK(screensaver_init() == ESP_OK, "the screensaver");
    s_main = lv_screen_active();
    run(3000);
    device.event(Kind::MainMeter, 5);
    run(1000);

    test_opening_asks_the_radio();
    test_layout_and_meters();
    test_display();
    test_restart();
    test_restart_without_the_radio();
    test_radio_values();
    test_cat();
    test_arci_starts_again();
    test_arci_forgets_the_filter_choice();
    test_antennas();
    test_locked();
    test_transmit_and_link_lost();
    test_macros();
    test_macro_refresh();
    test_edits_during_a_refresh();
    test_macros_announced_by_arci();
    test_waking_touch();
    test_waking_touch_on_macros();
    test_meters_on_the_main_screen();
    test_main_view_stays_current();
    test_idle_draws_nothing();
    test_held_close();
    test_arci_is_told_that_the_settings_are_open();
    test_knob_in_the_menu();
    test_memory();
    test_knob_through_all_rows();
    test_knob_in_the_rows();
    test_knob_in_the_screen_rows();
    test_knob_changes_the_radio();
    test_knob_and_the_restart();
    test_knob_wakes_the_display();
    test_knob_and_pages_for_touch();
    test_no_growth();

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}

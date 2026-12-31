// The settings of a build with the client of a radio unit: the real pages, editor, controller and subjects, touched as
// a finger does it, on top of a made-up client and the made-up rest (made_up_device). And what the main screen does
// while that client tells that its call is lost. Passwords here are made up
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "made_up_device.h"
#include "made_up_sound_scope.h"
#include "main_screen/function_word.h"
#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "radio/radio_subject_updater.h"
#include "radio/radio_subjects.h"
#include "radio/section_questions.h"
#include "remote/remote_client.h"
#include "remote/remote_cw.h"
#include "screen.h"
#include "settings/remote_keyboard.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"
#include "settings/layout.h"
#include "settings/settings_frame.h"
#include "settings/settings_screen.h"
#include "settings_boot.h"
#include "ui.h"

namespace {
using ui::Point;
using ui::RemoteField;
using ui::RemoteSetting;
using ui::RemoteState;
using ui::Section;
using ui::kWidth;

// ---- The made-up client

struct MadeUpClient {
    ui::RemoteData data;  // What it has stored, and its status
    bool connects = true, stores = true;
    int refreshes = 0, connects_asked = 0, disconnects_asked = 0, saves_asked = 0, selects_asked = 0;
    std::string password = "Old-one 7";  // As last stored
    bool password_passed = false;        // By the last save
    int cw_calls = 0, speed_wpm = 0, pitch_hz = 0;
    bool arci_heard = false;
    int arci_starts = 0;
    bool speaker_filtered = false, usb_filtered = true;  // Who was last said to hear the listening filter
} client;

// The status as the screens have been told it
ui::RemoteStatus s_told;
lv_subject_t s_status_subject;

void init_status_subject() {
    static bool done = false;
    if (done) return;
    lv_subject_init_pointer(&s_status_subject, &s_told);
    done = true;
}

void tell(const ui::RemoteStatus &status) {
    init_status_subject();
    client.data.status = s_told = status;
    lv_subject_notify(&s_status_subject);
}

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
// After the time in which something new ignores touch
void tap(Point at) {
    run(420);
    finger(true, at);
    finger(false, at);
}

constexpr float kRight = kWidth - 16, kUnit = 127;
constexpr int kItems = static_cast<int>(ui::kSectionCount);  // Every section is in the menu with the client

constexpr float kEditorMiddle = ui::settings_layout::kEditorY + ui::settings_layout::kEditorHeight / 2;

Section s_page = Section::Display;  // Where the last touch in the menu went
void tap_menu(Section section) {
    s_page = section;
    tap({80, 56 + (static_cast<int>(section) + 0.5f) * (480 - 56) / kItems});
}

ui::PageSpec page() { return ui::page_of(s_page, true, client.data.usb_sound); }
// The middle of a row in the columns of the open page
Point row_at(int row) {
    using namespace ui::settings_layout;
    const int left = static_cast<int>(page().left);
    const float column = row < left ? 0 : 1, place = static_cast<float>(row < left ? row : row - left);
    const float pitch = row_pitch(std::max(left, static_cast<int>(page().rows.size()) - left));
    return {kContentX + column * (kColumnWidth + kColumnGap) + kColumnWidth / 2,
            kFirstRowY + place * pitch + row_height(pitch) / 2};
}
// Gives a row the editor, by a finger. The points below do that first, and are then in the editor
void choose(int row) { tap(row_at(row)); }

Point option(int row, int number) {
    choose(row);
    return {kRight - (1.5f - number) * kUnit - (1 - number) * 4, kEditorMiddle};
}
// Of the three keys of "KEY jack", which take the long control
Point jack(int row, int number) {
    choose(row);
    const float width = (3 * kUnit + 8 - 8) / 3;
    return {kRight - 3 * kUnit - 8 + static_cast<float>(number) * (width + 4) + width / 2, kEditorMiddle};
}
// Of three short texts, which share the short control
Point third(int row, int number) {
    choose(row);
    constexpr float kControl = 2 * kUnit + ui::settings_layout::kKeyGap;
    const float width = (kControl - 2 * ui::settings_layout::kKeyGap) / 3;
    return {kRight - kControl + static_cast<float>(number) * (width + ui::settings_layout::kKeyGap) + width / 2, kEditorMiddle};
}
Point plus(int row) {
    choose(row);
    return {kRight - 20, kEditorMiddle};
}
Point minus(int row) {
    choose(row);
    return {kRight - 2 * kUnit + 16, kEditorMiddle};
}

// The rows of the pages
using ui::AudioClientRow;
using ui::CwClientRow;
using ui::RemoteRow;
using ui::WaterfallRow;
constexpr int at(RemoteRow row) { return static_cast<int>(row); }
constexpr int at(CwClientRow row) { return static_cast<int>(row); }
// Its place on the page, which depends on the USB sound card
int at(AudioClientRow row) { return static_cast<int>(ui::audio_client_list(client.data.usb_sound).place(row)); }
constexpr int at(WaterfallRow row) { return static_cast<int>(row); }

// Of the Remote page
Point off() { return option(at(RemoteRow::Connection), 0); }
Point on() { return option(at(RemoteRow::Connection), 1); }
Point profile_next() { return plus(at(RemoteRow::Profile)); }
Point edit() {
    choose(at(RemoteRow::RadioUnit));
    return {kRight - 60, kEditorMiddle};
}
// Of the editor
constexpr Point kCancel = {kRight - 180, 28}, kSave = {kRight - 60, 28};
constexpr Point kName = {120, 94}, kUser = {120, 162}, kPassword = {kWidth - 60, 162};

void type(const char *letters) {
    for (; *letters != 0; letters++) {
        int i = 0;
        while (i < ui::RemoteKeyboard::letter_count(ui::KeyboardLayer::Lower) &&
               ui::RemoteKeyboard::letter(ui::KeyboardLayer::Lower, i) != *letters) {
            i++;
        }
        const ui::Rect key = ui::RemoteKeyboard::letter_area(ui::KeyboardLayer::Lower, i);
        run(20);
        finger(true, {key.x + key.w / 2, key.y + key.h / 2});
        finger(false, {key.x + key.w / 2, key.y + key.h / 2});
    }
}

void open_page(Section section) {
    if (lv_screen_active() == s_main) tap({kWidth - 20, 20});
    tap_menu(section);
    run(400);
}

// The letters of the screen, line by line and without spaces
std::string letters() {
    sim_letter_count = 0;
    lv_obj_invalidate(lv_screen_active());
    sim_refresh_us();
    std::vector<sim_letter_t> all(sim_letters, sim_letters + sim_letter_count);
    std::ranges::sort(all, {}, [](const sim_letter_t &letter) { return std::pair(letter.at.y, letter.at.x); });
    std::string text;
    for (const sim_letter_t &letter : all) {
        if (letter.code > ' ' && letter.code < 128) text += static_cast<char>(letter.code);
    }
    return text;
}

bool shows(std::string text) {
    std::erase(text, ' ');
    return letters().find(text) != std::string::npos;
}

// ---- Tests

void test_page_asks_once() {
    open_page(Section::Waterfall);
    const int before = client.refreshes;
    tap_menu(Section::Remote);
    run(3000);
    CHECK(client.refreshes == before + 1, "%d questions for the status", client.refreshes - before);
    sim_refresh_us();
    sim_reset_stats();
    run(1000);
    CHECK(sim_stats.pixels == 0, "%llu pixels without a change", static_cast<unsigned long long>(sim_stats.pixels));
    const auto before_status = picture();
    client.data.status = {.state = RemoteState::Error, .reason = ui::RemoteReason::NoAnswer,
                          .last_error = ui::RemoteReason::NoAnswer};
    run(200);
    CHECK(picture() != before_status, "a new status is shown");
    client.data.status = {};
    run(200);
}

void test_audio_loss() {
    open_page(Section::Remote);
    const ui::RemoteData before = client.data;
    std::strcpy(client.data.profiles[0].host, "radio.example.net");
    client.data.selected = 0;
    tell({.state = RemoteState::Connected, .coding_rate_hz = 16000});
    client.data.audio_loss = 3;
    run(200);
    CHECK(shows("Connected, audio 16 kHz, 0.3 % lost"), "%s", letters().c_str());
    const auto drawn = [] {
        sim_refresh_us();
        sim_reset_stats();
        run(1000);
        return sim_stats.pixels;
    };
    CHECK(drawn() == 0, "the same number is not drawn again");
    const auto first = picture();
    client.data.audio_loss = 4;
    sim_refresh_us();
    sim_reset_stats();
    run(200);
    CHECK(sim_stats.pixels > 0 && sim_stats.pixels < static_cast<uint64_t>(first.size()) / 4,
          "%llu pixels for a new number", static_cast<unsigned long long>(sim_stats.pixels));
    CHECK(shows("Connected, audio 16 kHz, 0.4 % lost"), "%s", letters().c_str());
    CHECK(drawn() == 0, "and then nothing");
    client.data.audio_loss.reset();
    run(200);
    CHECK(shows("Connected, audio 16 kHz") && !shows("lost"), "%s", letters().c_str());
    client.data = before;
    tell(before.status);
    run(200);
}

void test_connection() {
    client.data.profiles[0] = {};
    tap(on());
    CHECK(client.connects_asked == 0, "no address, no call");
    std::strcpy(client.data.profiles[0].host, "radio.example.net");
    client.connects = false;
    tap(on());
    CHECK(client.connects_asked == 1 && !client.data.status.wanted(), "refused by the client");
    client.connects = true;
    tap(on());
    CHECK(client.connects_asked == 2 && client.data.status.wanted(), "on");

    run(5000);  // Until the message of the refusal is gone
    choose(at(RemoteRow::Connection));
    const auto page = picture();
    tap(profile_next());
    CHECK(client.selects_asked == 0 && client.data.selected == 0, "the profile is fixed while connected");
    run(5000);
    tap(edit());
    run(500);
    tap(kSave);
    CHECK(client.saves_asked == 0, "no editor while connected");
    run(5000);
    choose(at(RemoteRow::Connection));
    CHECK(picture() == page, "the page is as before");

    tap(off());
    CHECK(client.disconnects_asked == 1 && !client.data.status.wanted(), "off");
    tap(profile_next());
    CHECK(client.data.selected == 1, "profile %d", client.data.selected);
}

void test_editor() {
    client.data.profiles[1] = {.name = "Cabin", .host = "cabin.example.net", .user = "operator", .password_set = true};
    run(200);
    tap(edit());
    type(".se");
    tap(kName);
    type("2");
    tap(kSave);
    CHECK(client.saves_asked == 1 && !client.password_passed && client.password == "Old-one 7", "the password stays");
    CHECK(std::string(client.data.profiles[1].host) == "cabin.example.net.se" &&
              std::string(client.data.profiles[1].name) == "Cabin2",
          "stored \"%s\" \"%s\"", client.data.profiles[1].host, client.data.profiles[1].name);
    run(5000);
    tap(option(at(RemoteRow::ConnectAtStart), 1));  // The editor is gone: this is the page
    CHECK(client.data.value(RemoteSetting::ConnectAtStart) == 1, "the page is back after SAVE");

    tap(edit());
    tap(kPassword);
    type("new-one");
    tap(kSave);
    CHECK(client.saves_asked == 2 && client.password_passed && client.password == "new-one", "the new password is stored");

    tap(edit());
    tap(kUser);
    type("x");
    tap(kCancel);
    run(5000);
    CHECK(client.saves_asked == 2 && std::string(client.data.profiles[1].user) == "operator", "CANCEL stores nothing");

    client.stores = false;
    tap(edit());
    tap(kUser);
    type("x");
    tap(kSave);
    CHECK(client.saves_asked == 3, "asked");
    run(5000);
    client.stores = true;
    tap(kSave);
    CHECK(client.saves_asked == 4 && std::string(client.data.profiles[1].user) == "operatorx",
          "a refused write keeps the editor and what was typed: %d saves, \"%s\"", client.saves_asked,
          client.data.profiles[1].user);
    run(5000);
}

int setting(RemoteSetting which) { return client.data.value(which); }

// On the CW page, which is open
void test_sidetone_pitch() {
    const Point down = minus(at(CwClientRow::SidetonePitch)), up = plus(at(CwClientRow::SidetonePitch));
    tap(down);
    CHECK(setting(RemoteSetting::SidetonePitchHz) == ui::kRemotePitchOfRadio, "nothing below the radio's: %d",
          setting(RemoteSetting::SidetonePitchHz));
    tap(up);
    CHECK(setting(RemoteSetting::SidetonePitchHz) == 300, "%d", setting(RemoteSetting::SidetonePitchHz));
    run(420);
    finger(true, up);
    run(900);
    finger(false, up);
    CHECK(setting(RemoteSetting::SidetonePitchHz) >= 450, "held, the key repeats: %d",
          setting(RemoteSetting::SidetonePitchHz));
    for (int i = 0; i < 20; i++) tap(up);
    CHECK(setting(RemoteSetting::SidetonePitchHz) == 1000, "%d", setting(RemoteSetting::SidetonePitchHz));
    for (int i = 0; i < 20; i++) tap(down);
    CHECK(setting(RemoteSetting::SidetonePitchHz) == ui::kRemotePitchOfRadio, "back to the radio's: %d",
          setting(RemoteSetting::SidetonePitchHz));
}

void test_rows_reach_the_client() {
    open_page(Section::Remote);
    tap(option(at(RemoteRow::ConnectAtStart), 1));
    tap(plus(at(RemoteRow::JitterBuffer)));
    tap(plus(at(RemoteRow::KeyDelay)));
    tap(plus(at(RemoteRow::TxTimeLimit)));
    CHECK(setting(RemoteSetting::ConnectAtStart) == 1 && setting(RemoteSetting::JitterMs) == 100 &&
              setting(RemoteSetting::KeyDelayMs) == 90 && setting(RemoteSetting::TxLimitS) == 360,
          "at start %d, jitter %d, delay %d, limit %d", setting(RemoteSetting::ConnectAtStart),
          setting(RemoteSetting::JitterMs), setting(RemoteSetting::KeyDelayMs), setting(RemoteSetting::TxLimitS));

    device.power = false;  // The rows of the display work without the radio
    open_page(Section::Cw);
    tap(plus(at(CwClientRow::DisplaySidetone)));
    tap(jack(at(CwClientRow::KeyJack), 1));
    CHECK(setting(RemoteSetting::SidetoneVolume) == 6 && setting(RemoteSetting::PaddleReverse) == 1,
          "sidetone %d, paddle %d", setting(RemoteSetting::SidetoneVolume), setting(RemoteSetting::PaddleReverse));
    // A straight key leaves the paddle's direction as it was
    tap(jack(at(CwClientRow::KeyJack), 2));
    CHECK(setting(RemoteSetting::StraightKey) == 1 && setting(RemoteSetting::PaddleReverse) == 1,
          "straight %d, reverse %d", setting(RemoteSetting::StraightKey), setting(RemoteSetting::PaddleReverse));
    tap(jack(at(CwClientRow::KeyJack), 0));
    CHECK(setting(RemoteSetting::StraightKey) == 0 && setting(RemoteSetting::PaddleReverse) == 0,
          "a paddle: straight %d, reverse %d", setting(RemoteSetting::StraightKey),
          setting(RemoteSetting::PaddleReverse));
    tap(jack(at(CwClientRow::KeyJack), 1));
    test_sidetone_pitch();
    open_page(Section::Audio);
    tap(plus(at(AudioClientRow::MicGain)));
    tap(plus(at(AudioClientRow::SpeakerVolume)));
    CHECK(setting(RemoteSetting::MicGainDb) == 18 && setting(RemoteSetting::SpeakerVolume) == 9, "mic %d, speaker %d",
          setting(RemoteSetting::MicGainDb), setting(RemoteSetting::SpeakerVolume));
    // The mute delay has no meaning while full duplex is on
    tap(plus(at(AudioClientRow::PttOffMute)));
    CHECK(setting(RemoteSetting::PttOffMuteMs) == 150, "delay %d", setting(RemoteSetting::PttOffMuteMs));
    tap(option(at(AudioClientRow::FullDuplex), 1));
    tap(plus(at(AudioClientRow::PttOffMute)));
    CHECK(setting(RemoteSetting::FullDuplex) == 1 && setting(RemoteSetting::PttOffMuteMs) == 150, "duplex %d, delay %d",
          setting(RemoteSetting::FullDuplex), setting(RemoteSetting::PttOffMuteMs));
    tap(option(at(AudioClientRow::FullDuplex), 0));
    CHECK(setting(RemoteSetting::FullDuplex) == 0, "duplex off");
    device.power = true;
    run(4000);
    open_page(Section::Audio);
    run(1000);
    choose(at(AudioClientRow::RadioUsbInput));
    device.sent.clear();
    tap(plus(at(AudioClientRow::RadioUsbInput)));
    run(500);
    CHECK(device.sent.find("EX07100006;") != std::string::npos, "Radio USB TX is the radio's: %s", device.sent.c_str());
}

// ---- The SHIFT/WIDTH knob

void knob(radio::KnobEvent::Kind kind, int clicks = 0) {
    device.knob.push_back({kind, static_cast<int8_t>(clicks), lv_tick_get()});
    run(300);
}

// Into the open page, at its first row
void enter_page() {
    knob(radio::KnobEvent::Kind::Push);
    choose(0);
}
void leave_page() { knob(radio::KnobEvent::Kind::Hold); }

// SHIFT changes every setting of the client, but not the three that could drop the link by accident
void test_knob_on_the_client_rows() {
    using Kind = radio::KnobEvent::Kind;
    const ui::RemoteData before = client.data;
    client.data.status = {};
    client.data.selected = 0;
    open_page(Section::Remote);
    run(3000);
    enter_page();
    for (const RemoteRow row : {RemoteRow::Connection, RemoteRow::Profile, RemoteRow::RadioUnit}) {
        choose(at(row));
        for (const Kind kind : {Kind::Shift, Kind::Push}) {
            run(3000);
            const auto page_before = picture();
            const int asked = client.connects_asked + client.selects_asked + client.saves_asked;
            knob(kind, 1);
            CHECK(shows("TOUCH ONLY"), "row %d: %s", at(row), letters().c_str());
            run(3000);
            CHECK(picture() == page_before && client.connects_asked + client.selects_asked + client.saves_asked == asked,
                  "row %d: the knob changed something", at(row));
        }
    }
    // Every other row, reached by WIDTH from its neighbor
    const struct {
        Section section;
        int row;
        RemoteSetting setting;
    } kRows[] = {
        {Section::Remote, at(RemoteRow::ConnectAtStart), RemoteSetting::ConnectAtStart},
        {Section::Remote, at(RemoteRow::JitterBuffer), RemoteSetting::JitterMs},
        {Section::Remote, at(RemoteRow::KeyDelay), RemoteSetting::KeyDelayMs},
        {Section::Remote, at(RemoteRow::TxTimeLimit), RemoteSetting::TxLimitS},
        {Section::Audio, at(AudioClientRow::MicGain), RemoteSetting::MicGainDb},
        {Section::Audio, at(AudioClientRow::SpeakerVolume), RemoteSetting::SpeakerVolume},
        {Section::Audio, at(AudioClientRow::FullDuplex), RemoteSetting::FullDuplex},
        {Section::Audio, at(AudioClientRow::PttOffMute), RemoteSetting::PttOffMuteMs},
        {Section::Cw, at(CwClientRow::KeyJack), RemoteSetting::PaddleReverse},
        {Section::Cw, at(CwClientRow::DisplaySidetone), RemoteSetting::SidetoneVolume},
        {Section::Cw, at(CwClientRow::SidetonePitch), RemoteSetting::SidetonePitchHz},
    };
    for (const auto &row : kRows) {
        leave_page();
        open_page(row.section);
        enter_page();
        const int from = row.row > 0 ? row.row - 1 : row.row + 1;
        choose(from);
        knob(Kind::Width, row.row - from);
        if (row.setting == RemoteSetting::PttOffMuteMs) client.data.value(RemoteSetting::FullDuplex) = 0;
        run(500);
        // "KEY jack" stands over two settings
        const auto now = [&row] {
            const bool jack_row = row.setting == RemoteSetting::PaddleReverse;
            return std::pair(setting(row.setting), jack_row ? setting(RemoteSetting::StraightKey) : 0);
        };
        const auto value = now();
        knob(Kind::Shift, 1);
        if (now() == value) knob(Kind::Shift, -1);  // It was at the end
        CHECK(now() != value, "section %d row %d: SHIFT changes nothing, %d", static_cast<int>(row.section), row.row,
              value.first);
    }
    leave_page();
    tap({150, 28});  // CLOSE
    client.data.settings = before.settings;
    client.data.status = before.status;
    client.data.selected = before.selected;
    run(1000);
}

void test_cw_to_the_client() {
    CHECK(client.cw_calls == 1 && client.speed_wpm == 0 && client.pitch_hz > 0,
          "the pitch does not wait for the speed: %d: %d wpm %d Hz", client.cw_calls, client.speed_wpm, client.pitch_hz);
    lv_subject_set_int(&radio_cw_pitch_hz_subject, -1);
    CHECK(client.cw_calls == 1, "nothing is handed over while neither is known");
    device.console = {radio::ConsoleMessage::Kind::Value, radio::Control::KeyingSpeed, 22};
    run(500);
    CHECK(client.cw_calls == 2 && client.speed_wpm == 22 && client.pitch_hz == 0,
          "the speed does not wait for the pitch: %d: %d wpm %d Hz", client.cw_calls, client.speed_wpm, client.pitch_hz);
    lv_subject_set_int(&radio_cw_pitch_hz_subject, 700);
    CHECK(client.cw_calls == 3 && client.speed_wpm == 22 && client.pitch_hz == 700, "%d: %d wpm %d Hz", client.cw_calls,
          client.speed_wpm, client.pitch_hz);
    lv_subject_set_int(&radio_cw_pitch_hz_subject, 700);
    lv_subject_set_int(&radio_cw_speed_subject, 22);
    CHECK(client.cw_calls == 3, "only a change is handed over");
    device.console = {radio::ConsoleMessage::Kind::Value, radio::Control::KeyingSpeed, 25};
    run(500);
    CHECK(client.cw_calls == 4 && client.speed_wpm == 25, "%d: %d wpm", client.cw_calls, client.speed_wpm);
}

void test_keyer_speed() {
    device.keyer_wpm = 50;  // Faster than the keyer of the display
    open_page(Section::Waterfall);
    device.sent.clear();
    open_page(Section::Cw);
    run(1000);
    CHECK(device.sent.find(radio::kCwClientQuestions) != std::string::npos, "the page asks %s", device.sent.c_str());
    CHECK(shows("50 WPM") && client.speed_wpm == 50, "shown as the radio has it: %s", letters().c_str());
    device.sent.clear();
    tap(plus(at(CwClientRow::KeyerSpeed)));
    run(1000);
    CHECK(device.sent.find("KS") == std::string::npos, "no faster than 50: %s", device.sent.c_str());
    tap(minus(at(CwClientRow::KeyerSpeed)));
    run(2000);
    CHECK(device.sent.find("KS040;") != std::string::npos && device.keyer_wpm == 40, "one step down: %s",
          device.sent.c_str());
    CHECK(shows("40 WPM") && client.speed_wpm == 40, "the display keys with it: %d wpm", client.speed_wpm);
    tap(minus(at(CwClientRow::KeyerSpeed)));
    run(2000);
    CHECK(device.keyer_wpm == 39 && shows("39 WPM") && client.speed_wpm == 39, "%d wpm", device.keyer_wpm);
    tap(plus(at(CwClientRow::KeyerSpeed)));
    run(2000);
    CHECK(device.keyer_wpm == 40, "%d wpm", device.keyer_wpm);

    lv_subject_set_int(&radio_lock_subject, 1);
    run(200);
    device.sent.clear();
    tap(minus(at(CwClientRow::KeyerSpeed)));
    run(1000);
    CHECK(device.sent.find("KS0") == std::string::npos && device.keyer_wpm == 40, "locked: %s", device.sent.c_str());
    CHECK(shows("LOCKED"), "the refusal is shown: %s", letters().c_str());
    lv_subject_set_int(&radio_lock_subject, 0);
    run(5000);
}

// ---- The call is lost

using ui::RemoteReason;
using ui::RemoteStatus;

constexpr RemoteStatus kCallUp = {.state = RemoteState::Connected};
constexpr RemoteStatus kSilent = {.state = RemoteState::Connected, .reason = RemoteReason::AudioLost};
constexpr RemoteStatus kFirstCall = {.state = RemoteState::Calling};
constexpr RemoteStatus failed(RemoteReason reason) { return {.state = RemoteState::Error, .reason = reason, .last_error = reason}; }
constexpr RemoteStatus calling_after(RemoteReason reason) { return {.state = RemoteState::Calling, .last_error = reason}; }

constexpr Point kSettingsClose = {150, 28};
constexpr float kRulerY = ui::main_layout::kBottomRowY + 60;
const Point kFilter = {ui::top_layout::kFilterX + 40, 50};
const Point kAttenuator = {ui::main_layout::column_x(static_cast<int>(ui::FunctionKey::Attenuator)) +
                               ui::main_layout::kColumnPitch / 2,
                           ui::main_layout::kWordsTouchY + 20};

bool filter_open() { return !lv_obj_is_hidden(lv_obj_get_child(s_main, -2)); }
bool strip_open() { return !lv_obj_is_hidden(lv_obj_get_child(s_main, -3)); }

// SSB with a filter of 200 to 2800 Hz
void receive_ssb() {
    kenwood_if_data_t data = {};
    data.mode = 2;
    radio_subject_set_pointer_async(&radio_if_data_subject, &data, sizeof data);
    lv_subject_set_int(&radio_sh_filter_subject, 9);
    lv_subject_set_int(&radio_sl_filter_subject, 3);
    lv_subject_set_int(&radio_filter_subject, 1);
    device.event(radio::RadioEvent::Kind::MainMeter, 21);
    run(2000);
}

void show_main_screen() {
    if (lv_screen_active() != s_main) tap(kSettingsClose);
    run(400);
    device.link = device.power = true;
    tell(kCallUp);
    run(6000);  // Until a message is gone
    receive_ssb();
    CHECK(lv_screen_active() == s_main && !shows("REMOTE LOST") && !shows("NO ARCI"), "no mark to begin with");
}

// Eight items in this order, to a finger and to the knob
void test_menu() {
    struct Item {
        Section section;
        const char *only_there;  // A text of its page
    };
    constexpr Item kMenu[] = {
        {Section::Display, "F-key labels"},     {Section::Audio, "Speaker volume"},
        {Section::Cw, "Keyer speed"},           {Section::Waterfall, "Noise cleaning"},
        {Section::Antennas, "Use antenna switch"}, {Section::Macros, "ALL MACROS"},
        {Section::Remote, "Connect at start"},  {Section::Cat, "CAT polling"},
    };
    static_assert(std::size(kMenu) == ui::kSectionCount);
    show_main_screen();
    open_page(Section::Display);
    for (int i = 1; i <= kItems; i++) {
        knob(radio::KnobEvent::Kind::Width, 1);
        run(400);
        const Item &item = kMenu[i % kItems];
        CHECK(shows(item.only_there), "the knob, item %d: %s", i % kItems, letters().c_str());
    }
    knob(radio::KnobEvent::Kind::Width, -1);
    run(400);
    CHECK(shows(kMenu[kItems - 1].only_there), "to the left from the first one: %s", letters().c_str());
    for (const Item &item : kMenu) {
        open_page(item.section);
        CHECK(shows(item.only_there), "a finger, section %d: %s", static_cast<int>(item.section), letters().c_str());
    }
    tap(kSettingsClose);
    run(400);
}

// The received sound below small frequencies, which only this firmware offers: the choice is saved and counts at once
void test_waterfall_row() {
    show_main_screen();
    CHECK(scope.opens == 0, "off at first");
    open_page(Section::Waterfall);
    const int row = static_cast<int>(ui::WaterfallRow::Waterfall);
    choose(row);
    run(420);
    CHECK(shows("Waterfall") && shows("Large frequency"), "%s", letters().c_str());
    tap(third(row, 1));
    run(420);
    CHECK(lv_subject_get_int(&radio_waterfall_subject) == 1 && device.saved.waterfall == ui::Waterfall::Small, "SMALL is saved");
    CHECK(shows("Small frequency, sound below"), "%s", letters().c_str());
    CHECK(scope.ticks == 0, "no picture over the settings");
    tap(kSettingsClose);
    run(1000);
    CHECK(lv_screen_active() == s_main && scope.open && scope.ticks > 20, "%d pictures on the main screen", scope.ticks);

    open_page(Section::Waterfall);
    const int ticks = scope.ticks;
    run(1000);
    CHECK(scope.ticks == ticks && !scope.drawing, "it goes on behind the settings");
    tap(third(row, 2));
    run(420);
    CHECK(lv_subject_get_int(&radio_waterfall_subject) == 2 && device.saved.waterfall == ui::Waterfall::Large, "LARGE is saved");
    CHECK(shows("Frequency at the top"), "%s", letters().c_str());
    tap(kSettingsClose);
    run(1000);
    CHECK(lv_screen_active() == s_main && scope.open && scope.ticks > ticks, "no picture in the higher area");

    open_page(Section::Waterfall);
    const int large_ticks = scope.ticks;
    tap(third(row, 0));
    run(420);
    CHECK(lv_subject_get_int(&radio_waterfall_subject) == 0 && device.saved.waterfall == ui::Waterfall::Off, "off is saved");
    tap(kSettingsClose);
    run(1000);
    CHECK(!scope.open && scope.ticks == large_ticks, "switched off");
}

// The deck below the small waterfall: dim without it, saved, counting on the main screen, and on the knob too
void test_deck_size_row() {
    show_main_screen();
    const int row = static_cast<int>(ui::WaterfallRow::DeckSize);
    open_page(Section::Waterfall);
    tap(option(row, 1));
    run(420);
    CHECK(shows("Deck size") && shows("Needs Waterfall SMALL"), "%s", letters().c_str());
    CHECK(device.saved.deck_size == ui::DeckSize::Slim, "a dim row changes");

    open_page(Section::Waterfall);
    tap(third(static_cast<int>(ui::WaterfallRow::Waterfall), 1));
    run(420);
    tap(kSettingsClose);
    run(1000);
    const int slim = scope.place.area.height;

    open_page(Section::Waterfall);
    choose(row);
    run(420);
    CHECK(shows("One line, more waterfall"), "%s", letters().c_str());
    tap(option(row, 1));
    run(420);
    CHECK(lv_subject_get_int(&radio_deck_size_subject) == 1 && device.saved.deck_size == ui::DeckSize::Tall,
          "TALL is saved");
    CHECK(shows("Two lines with headings"), "%s", letters().c_str());
    tap(kSettingsClose);
    run(1000);
    CHECK(scope.open && scope.place.area.height < slim, "no lower area above the tall deck");

    open_page(Section::Waterfall);
    enter_page();
    choose(row);
    knob(radio::KnobEvent::Kind::Shift, -1);
    CHECK(device.saved.deck_size == ui::DeckSize::Slim, "the knob");
    leave_page();
    tap(kSettingsClose);
    run(1000);
    CHECK(scope.open && scope.place.area.height == slim, "no higher area again");

    open_page(Section::Waterfall);
    tap(third(static_cast<int>(ui::WaterfallRow::Waterfall), 0));
    run(420);
    show_main_screen();
}

// The waveform of the sent sound, the other row for the client: dead without Waterfall, saved, and counting on transmit
void test_tx_wave_row() {
    show_main_screen();
    open_page(Section::Waterfall);
    const int row = static_cast<int>(ui::WaterfallRow::TxWave);
    const int waterfall = static_cast<int>(ui::WaterfallRow::Waterfall);
    choose(row);
    run(420);
    CHECK(shows("TX waveform") && shows("Needs Waterfall"), "%s", letters().c_str());
    tap(option(row, 1));
    run(420);
    CHECK(lv_subject_get_int(&radio_tx_wave_subject) == 0 && !device.saved.tx_wave_enabled, "a dead row was changed");

    // The row follows Waterfall, changed on the same page
    tap(third(waterfall, 1));
    run(420);
    choose(row);
    run(420);
    CHECK(shows("Curve on transmit"), "%s", letters().c_str());
    tap(option(row, 1));
    run(420);
    CHECK(lv_subject_get_int(&radio_tx_wave_subject) == 1 && device.saved.tx_wave_enabled, "on is saved");
    CHECK(shows("Your audio in the curve's place"), "%s", letters().c_str());

    tap(third(waterfall, 0));
    run(420);
    choose(row);
    run(420);
    CHECK(shows("Needs Waterfall"), "%s", letters().c_str());
    tap(option(row, 0));
    run(420);
    CHECK(lv_subject_get_int(&radio_tx_wave_subject) == 1 && device.saved.tx_wave_enabled, "the value is not kept");

    tap(third(waterfall, 1));
    run(420);
    tap(kSettingsClose);
    run(1000);
    device.event(radio::RadioEvent::Kind::Tx);
    run(1000);
    CHECK(lv_screen_active() == s_main && scope.open && scope.look.wave, "no waveform on transmit");
    device.event(radio::RadioEvent::Kind::Rx);
    run(1000);
    CHECK(!scope.look.wave, "the waveform stays on receive");

    open_page(Section::Waterfall);
    tap(option(row, 0));
    run(420);
    CHECK(lv_subject_get_int(&radio_tx_wave_subject) == 0 && !device.saved.tx_wave_enabled, "off is saved");
    CHECK(shows("Curve on transmit"), "%s", letters().c_str());
    tap(third(waterfall, 0));
    run(420);
    tap(kSettingsClose);
    run(1000);
    CHECK(!scope.open, "switched off");
}

// Of the four keys of "Averaging" and of "Speed", which take the long control
Point averaging_key(int row, int number) {
    choose(row);
    const ui::RowSpec &spec = page().rows[static_cast<size_t>(row)];
    const ui::OptionWidths widths = ui::option_widths(spec);
    float x = kRight - ui::control_width(spec);
    for (int i = 0; i < number; i++) x += widths[static_cast<size_t>(i)] + ui::settings_layout::kKeyGap;
    return {x + widths[static_cast<size_t>(number)] / 2, kEditorMiddle};
}

// How the waterfall is drawn: dead without it, saved, told to the picture, and on the knob as the other rows
void test_waterfall_tuning_rows() {
    show_main_screen();
    open_page(Section::Waterfall);
    const int waterfall = static_cast<int>(ui::WaterfallRow::Waterfall);
    const int gain = static_cast<int>(ui::WaterfallRow::SoundGain);
    const int contrast = static_cast<int>(ui::WaterfallRow::SoundContrast);
    const int averaging = static_cast<int>(ui::WaterfallRow::SoundAveraging);
    const int flatten = static_cast<int>(ui::WaterfallRow::SoundFlatten);
    const int speed = static_cast<int>(ui::WaterfallRow::SoundSpeed);
    const int cleaning = static_cast<int>(ui::WaterfallRow::SoundCleaning);
    const auto values = [] {
        return std::array{lv_subject_get_int(&radio_sound_gain_subject), lv_subject_get_int(&radio_sound_contrast_subject),
                          lv_subject_get_int(&radio_sound_averaging_subject),
                          lv_subject_get_int(&radio_sound_flatten_subject),
                          lv_subject_get_int(&radio_sound_speed_subject),
                          lv_subject_get_int(&radio_sound_cleaning_subject)};
    };
    const std::array defaults = {0, 5, 0, 2, 0, 0};
    CHECK(values() == defaults, "not the defaults to begin with");

    for (const Point &at : {plus(gain), plus(contrast), averaging_key(averaging, 2), third(flatten, 2),
                             averaging_key(speed, 2), averaging_key(cleaning, 2)}) {
        tap(at);
        run(420);
        CHECK(shows("Needs Waterfall"), "%s", letters().c_str());
    }
    CHECK(values() == defaults, "a dead row was changed");

    tap(third(waterfall, 1));
    run(420);
    tap(plus(gain));
    tap(plus(gain));
    run(420);
    CHECK(values()[0] == 2 && device.saved.sound_gain_db == 2 && shows("+2 dB"), "gain: %d, %s", values()[0],
          letters().c_str());
    tap(minus(gain));
    run(420);
    CHECK(values()[0] == 1 && device.saved.sound_gain_db == 1, "gain down: %d", values()[0]);
    // -1 dB is a value like another, not one that is not known
    const auto gain_is = [&](int db, const char *shown) {
        run(420);
        CHECK(values()[0] == db && device.saved.sound_gain_db == db && shows(shown), "gain not %d: %d, %s", db, values()[0],
              letters().c_str());
    };
    tap(minus(gain));
    gain_is(0, "0 dB");
    tap(minus(gain));
    gain_is(-1, "-1 dB");
    tap(minus(gain));
    gain_is(-2, "-2 dB");
    tap(plus(gain));
    gain_is(-1, "-1 dB");
    tap(plus(gain));
    gain_is(0, "0 dB");
    tap(plus(gain));
    gain_is(1, "+1 dB");
    tap(plus(contrast));
    run(420);
    CHECK(values()[1] == 6 && device.saved.sound_contrast == 6, "contrast: %d", values()[1]);
    tap(averaging_key(averaging, 2));
    run(420);
    CHECK(values()[2] == 2 && device.saved.sound_averaging == ui::SoundAveraging::Medium, "averaging: %d", values()[2]);
    tap(third(flatten, 1));
    run(420);
    CHECK(values()[3] == 2 && shows("On in DATA modes"), "flatten: %d, %s", values()[3], letters().c_str());
    tap(third(flatten, 0));
    run(420);
    CHECK(values()[3] == 0 && device.saved.sound_flatten == ui::SoundFlatten::Off, "flatten: %d", values()[3]);
    tap(third(flatten, 2));
    run(420);
    CHECK(values()[3] == 1 && device.saved.sound_flatten == ui::SoundFlatten::On, "flatten: %d", values()[3]);
    tap(averaging_key(cleaning, 2));
    run(420);
    CHECK(values()[5] == 2 && device.saved.sound_cleaning == ui::SoundCleaning::High, "cleaning: %d", values()[5]);
    tap(averaging_key(cleaning, 1));
    run(420);
    CHECK(values()[5] == 1 && device.saved.sound_cleaning == ui::SoundCleaning::Low, "cleaning: %d", values()[5]);
    tap(averaging_key(speed, 0));
    run(420);
    CHECK(values()[4] == 3 && device.saved.sound_speed == ui::SoundSpeed::Rapid, "speed: %d", values()[4]);
    CHECK(shows("About 60 rows a second"), "%s", letters().c_str());
    tap(averaging_key(speed, 3));
    run(420);
    CHECK(values()[4] == 2 && device.saved.sound_speed == ui::SoundSpeed::Long, "speed: %d", values()[4]);
    CHECK(shows("Over a minute, for FT8"), "%s", letters().c_str());
    tap(averaging_key(speed, 2));
    run(420);
    CHECK(values()[4] == 1 && device.saved.sound_speed == ui::SoundSpeed::Slow, "speed: %d", values()[4]);

    tap(kSettingsClose);
    run(1000);
    const sound_scope::Tuning told = {.gain_db = 1, .contrast = 6, .averaging = 2, .flatten = true,
                                      .speed = sound_scope::Speed::Slow, .cleaning = 1};
    CHECK(scope.look.tuning == told,
          "the picture is told gain %d contrast %d averaging %d", scope.look.tuning.gain_db, scope.look.tuning.contrast,
          scope.look.tuning.averaging);

    // SHIFT changes each of them, reached by WIDTH from the row before
    using Kind = radio::KnobEvent::Kind;
    open_page(Section::Waterfall);
    enter_page();
    for (const int row : {gain, contrast, averaging, flatten, cleaning, speed}) {
        choose(row - 1);
        knob(Kind::Width, 1);
        run(500);
        const auto before = values();
        knob(Kind::Shift, 1);
        if (values() == before) knob(Kind::Shift, -1);  // It was at the end
        CHECK(values() != before, "row %d: SHIFT changes nothing", row);
    }
    // And through -1 dB and back
    choose(gain);
    for (int i = 0; i < 30 && values()[0] > 0; i++) knob(Kind::Shift, -1);
    for (const int clicks : {-1, -1, 1, 1}) {
        const int before = values()[0];
        knob(Kind::Shift, clicks);
        CHECK(values()[0] == before + clicks, "SHIFT %d from %d dB gives %d dB", clicks, before, values()[0]);
    }
    leave_page();

    tap(minus(gain));
    for (int i = 0; i < 30 && values()[0] != 0; i++) tap(values()[0] > 0 ? minus(gain) : plus(gain));
    while (values()[1] != 5) tap(values()[1] > 5 ? minus(contrast) : plus(contrast));
    tap(averaging_key(averaging, 0));
    tap(third(flatten, 1));
    tap(averaging_key(speed, 1));
    tap(averaging_key(cleaning, 0));
    run(420);
    CHECK(values() == defaults, "not back to the defaults");
    tap(third(waterfall, 0));
    run(420);
    tap(kSettingsClose);
    run(1000);
    CHECK(!scope.open, "switched off");
}

// The colors of the waterfall: dead without it, saved and told to the picture
void test_waterfall_colors() {
    show_main_screen();
    open_page(Section::Waterfall);
    const int colors = static_cast<int>(ui::WaterfallRow::SoundColors);
    const int waterfall = static_cast<int>(ui::WaterfallRow::Waterfall);
    tap(option(colors, 1));
    run(420);
    CHECK(shows("Needs Waterfall") && lv_subject_get_int(&radio_sound_colors_subject) == 0, "a dead row: %s",
          letters().c_str());
    tap(third(waterfall, 1));
    run(420);
    tap(option(colors, 1));
    run(420);
    CHECK(lv_subject_get_int(&radio_sound_colors_subject) == 1 && device.saved.sound_colors == ui::SoundColors::Classic,
          "colors: %d", lv_subject_get_int(&radio_sound_colors_subject));
    tap(kSettingsClose);
    run(1000);
    CHECK(scope.look.tuning.colors == sound_scope::Colors::Classic, "the picture is not told the colors");
    open_page(Section::Waterfall);
    tap(option(colors, 0));
    run(420);
    CHECK(lv_subject_get_int(&radio_sound_colors_subject) == 0 && device.saved.sound_colors == ui::SoundColors::Blue,
          "colors back");
    tap(third(waterfall, 0));
    run(420);
    tap(kSettingsClose);
    run(1000);
}

// A firmware with the USB sound card has one row more. It is asked when the settings open
void test_sidetone_to_pc() {
    show_main_screen();
    client.data.usb_sound = true;
    open_page(Section::Cw);
    const int to_pc = setting(RemoteSetting::SidetoneToPc), sidetone = setting(RemoteSetting::SidetoneVolume);
    tap(plus(at(CwClientRow::SidetoneToPc)));
    CHECK(setting(RemoteSetting::SidetoneToPc) == to_pc + 1, "one step up: %d", setting(RemoteSetting::SidetoneToPc));
    run(420);
    tap(minus(at(CwClientRow::SidetoneToPc)));
    CHECK(setting(RemoteSetting::SidetoneToPc) == to_pc, "and down: %d", setting(RemoteSetting::SidetoneToPc));
    CHECK(setting(RemoteSetting::SidetoneVolume) == sidetone, "that of the display stays");
    show_main_screen();
    client.data.usb_sound = false;
}

// With and without the USB sound card, each row of the audio page changes what it names and nothing else: a setting of
// the client, or a menu of the radio
void test_each_audio_row_changes_its_own() {
    const ui::RemoteData before = client.data;
    const struct {
        AudioClientRow row;
        RemoteSetting setting;
    } kOfClient[] = {
        {AudioClientRow::SpeakerVolume, RemoteSetting::SpeakerVolume},
        {AudioClientRow::PcUsbVolume, RemoteSetting::PcVolume},
        {AudioClientRow::MicGain, RemoteSetting::MicGainDb},
        {AudioClientRow::PttOffMute, RemoteSetting::PttOffMuteMs},
    };
    const struct {
        AudioClientRow row;
        const char *command;
    } kOfRadio[] = {
        {AudioClientRow::RadioUsbOutput, "EX072"}, {AudioClientRow::RadioUsbInput, "EX071"},
        {AudioClientRow::Acc2Output, "EX074"},     {AudioClientRow::Acc2Input, "EX073"},
        {AudioClientRow::FmMicGain, "EX053"},
    };
    for (const bool usb_sound : {false, true}) {
        show_main_screen();
        client.data.usb_sound = usb_sound;
        client.data.value(RemoteSetting::FullDuplex) = 0;
        open_page(Section::Audio);
        run(1000);
        for (const auto &[row, setting] : kOfClient) {
            if (row == AudioClientRow::PcUsbVolume && !usb_sound) continue;
            auto expected = client.data.settings;
            const int step = ui::remote_range(setting).step;
            int &value = expected[static_cast<size_t>(setting)];
            const bool at_top = value >= ui::remote_range(setting).max;
            value += at_top ? -step : step;
            tap(at_top ? minus(at(row)) : plus(at(row)));
            CHECK(client.data.settings == expected, "USB sound %d, row %d: not setting %d alone", usb_sound, at(row),
                  static_cast<int>(setting));
        }
        const auto settings = client.data.settings;
        for (const auto &[row, command] : kOfRadio) {
            choose(at(row));
            device.sent.clear();
            tap(plus(at(row)));
            run(500);
            CHECK(device.sent.find(command) != std::string::npos, "USB sound %d, row %d: %s", usb_sound, at(row),
                  device.sent.c_str());
            tap(minus(at(row)));
            run(500);
        }
        CHECK(client.data.settings == settings, "a row of the radio changed a setting of the client");
    }
    // The knob takes the row at the same place
    const int volume = setting(RemoteSetting::PcVolume);
    enter_page();
    choose(at(AudioClientRow::PcUsbVolume));
    knob(radio::KnobEvent::Kind::Shift, -1);
    CHECK(setting(RemoteSetting::PcVolume) == volume - 1, "the knob: %d", setting(RemoteSetting::PcVolume));
    leave_page();
    show_main_screen();
    client.data = before;
}

// Where the listening filter is heard: the display's own two settings, saved and told to the client. The one for PC USB
// is only there with the USB sound card
void test_listen_sound_rows() {
    using Kind = radio::KnobEvent::Kind;
    show_main_screen();
    open_page(Section::Audio);
    CHECK(shows("Speaker in LISTEN") && !shows("PC USB in LISTEN"), "%s", letters().c_str());
    show_main_screen();
    client.data.usb_sound = true;
    open_page(Section::Audio);
    CHECK(shows("Speaker in LISTEN") && shows("PC USB in LISTEN"), "%s", letters().c_str());
    const int speaker = at(AudioClientRow::ListenSpeaker), usb = at(AudioClientRow::ListenPcUsb);
    const auto now = [] {
        return std::array<int, 6>{lv_subject_get_int(&radio_listen_speaker_subject),
                                  lv_subject_get_int(&radio_listen_usb_subject),
                                  static_cast<int>(device.saved.listen_speaker),
                                  static_cast<int>(device.saved.listen_usb),
                                  client.speaker_filtered, client.usb_filtered};
    };
    CHECK((now() == std::array{0, 1, 0, 1, 1, 0}), "not the defaults to begin with");
    tap(option(speaker, 1));
    run(420);
    CHECK((now() == std::array{1, 1, 1, 1, 0, 0}), "both WIDE");
    tap(option(usb, 0));
    run(420);
    CHECK((now() == std::array{1, 0, 1, 0, 0, 1}), "PC USB FILTERED, the speaker WIDE");

    // The knob too, back to what they were
    enter_page();
    choose(speaker);
    knob(Kind::Shift, -1);
    choose(usb);
    knob(Kind::Shift, 1);
    CHECK((now() == std::array{0, 1, 0, 1, 1, 0}), "the knob");

    leave_page();

    // The view of SSB, on the page Waterfall. It also sets how far the radio is opened for listening, so it is never
    // dim: it works with the waterfall off
    open_page(Section::Waterfall);
    const int view = at(WaterfallRow::ListenView);
    choose(view);
    run(420);
    CHECK(lv_subject_get_int(&radio_waterfall_subject) == 0 && !shows("Needs Waterfall"), "%s", letters().c_str());
    CHECK(shows("SSB view in LISTEN") && device.saved.listen_view == ui::ListenView::Wide, "%s", letters().c_str());
    tap(option(view, 0));
    run(420);
    CHECK(device.saved.listen_view == ui::ListenView::Voice, "3.4 kHz");
    tap(option(view, 1));
    run(420);
    CHECK(device.saved.listen_view == ui::ListenView::Wide, "5 kHz again");
    show_main_screen();
    client.data.usb_sound = false;
}

void test_mark_and_messages() {
    show_main_screen();
    tell({});
    tell(kFirstCall);
    run(200);
    CHECK(!shows("REMOTE LOST"), "the first call is not a loss");
    tell(failed(RemoteReason::NoAnswer));
    run(200);
    CHECK(shows("REMOTE LOST") && shows("NO ANSWER") && !shows("NO ARCI"), "%s", letters().c_str());
    run(6000);
    CHECK(shows("REMOTE LOST") && !shows("NO ANSWER"), "the mark stays, the message goes");
    tell(calling_after(RemoteReason::NoAnswer));
    run(200);
    tell(failed(RemoteReason::NoAnswer));
    run(200);
    CHECK(shows("REMOTE LOST") && !shows("NO ANSWER"), "no message again when it calls again");
    tell(failed(RemoteReason::Rejected));
    run(200);
    CHECK(shows("REJECTED"), "another reason has its message");
    tell(kCallUp);
    run(6000);
    CHECK(!shows("REMOTE LOST"), "the mark is gone with the call up");
    tell(kSilent);
    run(200);
    CHECK(shows("REMOTE LOST") && shows("NOTHING HEARD"), "nothing heard: %s", letters().c_str());
    tell(kCallUp);
    run(6000);
    tell(failed(RemoteReason::HungUp));
    run(200);
    CHECK(shows("RADIO UNIT HUNG UP"), "the longest message is whole: %s", letters().c_str());

    // The client gives up
    show_main_screen();
    tell(failed(RemoteReason::WrongPassword));
    tell({.reason = RemoteReason::WrongPassword, .last_error = RemoteReason::WrongPassword});
    run(200);
    CHECK(shows("WRONG PASSWORD") && !shows("REMOTE LOST"), "a wrong password: %s", letters().c_str());

    // What the page asks for reaches the main screen too
    show_main_screen();
    client.data.status = failed(RemoteReason::NetworkDown);
    remote_refresh_status();
    run(200);
    CHECK(shows("REMOTE LOST") && shows("NO NETWORK"), "a status that was asked for");
}

void test_which_mark() {
    show_main_screen();
    device.link = false;
    run(40'000);
    CHECK(shows("NO ARCI") && !shows("REMOTE LOST"), "without ARCI: %s", letters().c_str());
    tell(failed(RemoteReason::NoAnswer));
    run(200);
    CHECK(shows("REMOTE LOST") && !shows("NO ARCI"), "a lost call comes first");
    tell(kCallUp);
    run(200);
    CHECK(shows("NO ARCI") && !shows("REMOTE LOST"), "ARCI is still not heard");

    show_main_screen();
    device.power = false;
    run(4000);
    tell(failed(RemoteReason::NoAnswer));
    run(200);
    CHECK(shows("REMOTE LOST"), "what the radio said before is not known any more");
    device.power = true;
}

// The client hears of ARCI, which needs the TX time limit, also with the radio off
void test_arci_is_followed() {
    device.link = device.power = true;
    run(15'000);
    const int starts = client.arci_starts;
    device.arci_started = true;
    run(1100);
    CHECK(client.arci_heard && client.arci_starts == starts + 1, "a start of ARCI");
    device.link = false;
    run(40'000);
    CHECK(!client.arci_heard, "ARCI is lost");
    device.link = true;
    device.power = false;
    run(15'000);
    CHECK(client.arci_heard, "ARCI is back, with the radio off");
    device.power = true;
}

// Every touch of the screen but the gear
void touch_everywhere() {
    for (float y = 30; y < 480; y += 45) {
        for (float x = 30; x < kWidth; x += 74) {
            if (y < 80 && x > kWidth - 180) continue;
            tap({x, y});
        }
    }
}

void test_no_touch_reaches_the_radio() {
    show_main_screen();
    tell(failed(RemoteReason::NoAnswer));
    tell(kCallUp);
    run(6000);
    CHECK(device.switching_allowed, "the antenna may be switched");
    device.sent.clear();
    tap(kAttenuator);
    run(500);
    CHECK(!device.sent.empty(), "with the call up the key sends: %s", letters().c_str());

    tell(failed(RemoteReason::NoAnswer));
    CHECK(!device.switching_allowed, "no antenna switching while the call is lost");
    run(6000);
    device.sent.clear();
    tap(kAttenuator);
    run(200);
    CHECK(device.sent.empty(), "sent while the call is lost: %s", device.sent.c_str());
    touch_everywhere();
    CHECK(lv_screen_active() == s_main && !filter_open() && !strip_open(), "something opens while the call is lost");
    CHECK(device.sent.empty(), "sent while the call is lost: %s", device.sent.c_str());
}

void pull(float x, float distance) {
    finger(true, {x, kRulerY});
    for (int step = 1; step <= 5; step++) finger(true, {x + distance * step / 5, kRulerY});
}

void test_an_open_filter_closes() {
    show_main_screen();
    tap(kFilter);
    run(1000);
    CHECK(filter_open() && strip_open(), "the small filter opens the large one");

    // A handle, wherever it is
    float handle = 0;
    for (float x = 40; x < kWidth - 80 && handle == 0; x += 20) {
        run(500);
        device.sent.clear();
        pull(x, 60);
        finger(false, {x + 60, kRulerY});
        if (device.sent.find("SL") != std::string::npos) handle = x;
    }
    CHECK(handle != 0, "no handle found");
    receive_ssb();
    device.sent.clear();
    pull(handle, 60);
    CHECK(device.sent.find("SL") != std::string::npos, "a drag sends: %s", device.sent.c_str());

    device.sent.clear();
    tell(failed(RemoteReason::NoAnswer));
    for (int step = 1; step <= 5; step++) finger(true, {handle + 60 + 30 * step, kRulerY});
    finger(false, {handle + 210, kRulerY});
    run(1000);
    CHECK(!filter_open() && !strip_open(), "the large filter stays open");
    CHECK(device.sent.find("SL") == std::string::npos && device.sent.find("SH") == std::string::npos,
          "a drag that was cut off sends %s", device.sent.c_str());
}

Point cat_short(int row, int number) {
    choose(row);
    const float width = (2 * kUnit + 4 - 8) / 3;
    return {kRight - 2 * kUnit - 4 + number * (width + 4) + width / 2, kEditorMiddle};
}
const Point kConnector2 = {232 + (kRight - 240) * 3 / 4 + 8, 104};

void test_settings_while_lost() {
    show_main_screen();
    open_page(Section::Audio);
    run(2000);
    tell(failed(RemoteReason::NoAnswer));
    run(500);
    device.sent.clear();
    tap(plus(at(AudioClientRow::RadioUsbInput)));  // Of the radio
    CHECK(shows("Remote lost: dim keys cannot be changed"), "the page says why: %s", letters().c_str());
    CHECK(device.sent.empty(), "a row of the radio sends %s", device.sent.c_str());
    const int volume = setting(RemoteSetting::SpeakerVolume);
    tap(plus(at(AudioClientRow::SpeakerVolume)));
    CHECK(setting(RemoteSetting::SpeakerVolume) == volume + 1, "the client's own row works");

    open_page(Section::Cw);
    const int own = setting(RemoteSetting::SidetoneVolume);
    device.sent.clear();
    tap(plus(at(CwClientRow::Sidetone)));
    tap(plus(at(CwClientRow::KeyerSpeed)));  // The keyer speed is the radio's
    tap(plus(at(CwClientRow::DisplaySidetone)));
    CHECK(device.sent.empty() && setting(RemoteSetting::SidetoneVolume) != own, "CW: %s", device.sent.c_str());

    open_page(Section::Antennas);
    run(2000);
    device.sent.clear();
    const int connector = device.connector;
    tap(kConnector2);
    run(500);
    CHECK(device.sent.empty() && device.connector == connector, "a connector sends %s", device.sent.c_str());

    open_page(Section::Cat);
    const cat_ai_mode_t mode = device.ai_mode;
    tap(cat_short(1, 0));
    CHECK(device.ai_mode == mode, "the AI mode is the radio's");
    device.sent.clear();
    tap(cat_short(4, 2));  // ARCI's own
    run(500);
    CHECK(device.sent.find("UIXD1;") != std::string::npos, "the offset of ARCI: %s", device.sent.c_str());
    tap(cat_short(4, 0));
    run(500);
    device.sent.clear();
    tap(option(3, 0));
    run(500);
    CHECK(device.sent.find("UIDE0;") != std::string::npos, "the updates of ARCI: %s", device.sent.c_str());
    tap(option(3, 1));
    run(500);

    // The questions of a page wait for the call
    open_page(Section::Audio);
    run(15'000);
    device.sent.clear();
    open_page(Section::Antennas);
    open_page(Section::Audio);
    run(3000);
    CHECK(device.sent.find("EX") == std::string::npos, "asked while the call is lost: %s", device.sent.c_str());
    tell(kCallUp);
    run(3000);
    CHECK(device.sent.find("EX071") != std::string::npos, "not asked after the call is back: %s", device.sent.c_str());
    tap(kSettingsClose);
    run(400);
}
}  // namespace

// ---- remote_client.h

void remote_read(ui::RemoteData &data) { data = client.data; }
void remote_refresh_status() {
    client.refreshes++;
    if (s_told != client.data.status) tell(client.data.status);
}
ui::RemoteStatus remote_status() { return s_told; }
void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    init_status_subject();
    lv_subject_add_observer_obj(&s_status_subject, callback, owner, nullptr);
}

bool remote_connect(bool on) {
    (on ? client.connects_asked : client.disconnects_asked)++;
    if (!client.connects) return false;
    client.data.status = {.state = on ? RemoteState::Calling : RemoteState::Off};
    return true;
}

void remote_set(RemoteSetting setting, int value) { client.data.value(setting) = value; }

void remote_follow_arci(bool heard, bool started) {
    client.arci_heard = heard;
    if (started) client.arci_starts++;
}

bool remote_select_profile(int index) {
    client.selects_asked++;
    client.data.selected = index;
    return true;
}

bool remote_save_profile(int index, const ui::RemoteProfile &profile, const char *password) {
    client.saves_asked++;
    if (!client.stores) return false;
    client.data.profiles[index] = profile;
    client.password_passed = password != nullptr;
    if (password != nullptr) {
        client.password = password;
        client.data.profiles[index].password_set = true;
    }
    return true;
}

void remote_listen(uint16_t, uint16_t) {}
void remote_listen_off() {}

void remote_listen_outputs(bool speaker, bool usb) {
    client.speaker_filtered = speaker;
    client.usb_filtered = usb;
}

void remote_set_cw(int speed_wpm, int pitch_hz) {
    client.cw_calls++;
    client.speed_wpm = speed_wpm;
    client.pitch_hz = pitch_hz;
}

int main() {
    start_display();
    CHECK(radio_subjects_init() == ESP_OK, "the subjects");
    device.saved = {.ai_mode = AI_MODE_ON, .meters_at_top = ui::MetersAtTop::Three, .brightness = 200,
                    .screensaver_timeout = SCREENSAVER_5_MIN};
    device.saved.sound_contrast = ui::kSoundContrastDefault;  // As settings_load gives it without a stored one
    device.saved.sound_flatten = ui::SoundFlatten::Auto;
    device.saved.listen_usb = ui::ListenSound::Wide;           // The same
    device.saved.listen_view = ui::ListenView::Wide;           // The same
    client.data.settings = {0, 8, 5, 80, 0, 12, 300, 80, ui::kRemotePitchOfRadio, 0, 0, 0, 100, 20};
    ui_init();
    s_main = lv_screen_active();
    remote_cw_follow();
    run(3000);
    CHECK(client.speaker_filtered && !client.usb_filtered, "the client is not told at the start");

    test_cw_to_the_client();
    test_page_asks_once();
    test_audio_loss();
    test_connection();
    test_editor();
    test_rows_reach_the_client();
    test_keyer_speed();
    test_knob_on_the_client_rows();
    test_mark_and_messages();
    test_which_mark();
    test_no_touch_reaches_the_radio();
    test_an_open_filter_closes();
    test_settings_while_lost();
    test_arci_is_followed();
    test_sidetone_to_pc();
    test_each_audio_row_changes_its_own();
    test_waterfall_row();
    test_deck_size_row();
    test_tx_wave_row();
    test_waterfall_tuning_rows();
    test_listen_sound_rows();
    test_waterfall_colors();
    test_menu();

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}

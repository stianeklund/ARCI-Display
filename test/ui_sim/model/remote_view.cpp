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
#include "settings/settings_frame.h"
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
constexpr int kItems = static_cast<int>(ui::kSectionCount) + 1;  // With Remote

void tap_menu(Section section) { tap({80, 56 + (static_cast<int>(section) + 0.5f) * (480 - 56) / kItems}); }
float row_y(int row, int rows) {
    return 52 + (static_cast<float>(row) + 0.5f) * (rows > 8 ? 428.0f / 9 : rows > 7 ? 53.5f : rows > 6 ? 60.5f : 70);
}
Point option(int row, int rows, int number) { return {kRight - (1.5f - number) * kUnit - (1 - number) * 4, row_y(row, rows)}; }
// Of the three keys of "KEY jack", which take the long control
Point jack(int row, int rows, int number) {
    const float width = (3 * kUnit + 8 - 8) / 3;
    return {kRight - 3 * kUnit - 8 + static_cast<float>(number) * (width + 4) + width / 2, row_y(row, rows)};
}
Point plus(int row, int rows) { return {kRight - 20, row_y(row, rows)}; }

// Of the Remote page
const Point kOff = option(0, 7, 0), kOn = option(0, 7, 1), kProfileNext = plus(1, 7), kEdit = {kRight - 60, row_y(2, 7)};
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
    open_page(Section::MainScreen);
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
    tap(kOn);
    CHECK(client.connects_asked == 0, "no address, no call");
    std::strcpy(client.data.profiles[0].host, "radio.example.net");
    client.connects = false;
    tap(kOn);
    CHECK(client.connects_asked == 1 && !client.data.status.wanted(), "refused by the client");
    client.connects = true;
    tap(kOn);
    CHECK(client.connects_asked == 2 && client.data.status.wanted(), "on");

    run(5000);  // Until the message of the refusal is gone
    const auto page = picture();
    tap(kProfileNext);
    CHECK(client.selects_asked == 0 && client.data.selected == 0, "the profile is fixed while connected");
    run(5000);
    tap(kEdit);
    run(500);
    tap(kSave);
    CHECK(client.saves_asked == 0, "no editor while connected");
    run(5000);
    CHECK(picture() == page, "the page is as before");

    tap(kOff);
    CHECK(client.disconnects_asked == 1 && !client.data.status.wanted(), "off");
    tap(kProfileNext);
    CHECK(client.data.selected == 1, "profile %d", client.data.selected);
}

void test_editor() {
    client.data.profiles[1] = {.name = "Cabin", .host = "cabin.example.net", .user = "operator", .password_set = true};
    run(200);
    tap(kEdit);
    type(".se");
    tap(kName);
    type("2");
    tap(kSave);
    CHECK(client.saves_asked == 1 && !client.password_passed && client.password == "Old-one 7", "the password stays");
    CHECK(std::string(client.data.profiles[1].host) == "cabin.example.net.se" &&
              std::string(client.data.profiles[1].name) == "Cabin2",
          "stored \"%s\" \"%s\"", client.data.profiles[1].host, client.data.profiles[1].name);
    run(5000);
    tap(option(3, 7, 1));  // The editor is gone: this is the page
    CHECK(client.data.value(RemoteSetting::ConnectAtStart) == 1, "the page is back after SAVE");

    tap(kEdit);
    tap(kPassword);
    type("new-one");
    tap(kSave);
    CHECK(client.saves_asked == 2 && client.password_passed && client.password == "new-one", "the new password is stored");

    tap(kEdit);
    tap(kUser);
    type("x");
    tap(kCancel);
    run(5000);
    CHECK(client.saves_asked == 2 && std::string(client.data.profiles[1].user) == "operator", "CANCEL stores nothing");

    client.stores = false;
    tap(kEdit);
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

Point minus(int row, int rows) { return {kRight - 2 * kUnit + 16, row_y(row, rows)}; }

// On the CW page, which is open
void test_sidetone_pitch() {
    const Point down = minus(5, 8), up = plus(5, 8);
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
    tap(option(3, 7, 1));
    tap(plus(4, 7));
    tap(plus(5, 7));
    tap(plus(6, 7));
    CHECK(setting(RemoteSetting::ConnectAtStart) == 1 && setting(RemoteSetting::MicGainDb) == 18 &&
              setting(RemoteSetting::JitterMs) == 100 && setting(RemoteSetting::TxLimitS) == 360,
          "at start %d, mic %d, jitter %d, limit %d", setting(RemoteSetting::ConnectAtStart),
          setting(RemoteSetting::MicGainDb), setting(RemoteSetting::JitterMs), setting(RemoteSetting::TxLimitS));

    device.power = false;  // The rows of the display work without the radio
    open_page(Section::Cw);
    tap(plus(4, 8));
    tap(plus(6, 8));
    tap(jack(7, 8, 1));
    CHECK(setting(RemoteSetting::SidetoneVolume) == 6 && setting(RemoteSetting::KeyDelayMs) == 90 &&
              setting(RemoteSetting::PaddleReverse) == 1,
          "sidetone %d, delay %d, paddle %d", setting(RemoteSetting::SidetoneVolume), setting(RemoteSetting::KeyDelayMs),
          setting(RemoteSetting::PaddleReverse));
    // A straight key leaves the paddle's direction as it was
    tap(jack(7, 8, 2));
    CHECK(setting(RemoteSetting::StraightKey) == 1 && setting(RemoteSetting::PaddleReverse) == 1,
          "straight %d, reverse %d", setting(RemoteSetting::StraightKey), setting(RemoteSetting::PaddleReverse));
    tap(jack(7, 8, 0));
    CHECK(setting(RemoteSetting::StraightKey) == 0 && setting(RemoteSetting::PaddleReverse) == 0,
          "a paddle: straight %d, reverse %d", setting(RemoteSetting::StraightKey),
          setting(RemoteSetting::PaddleReverse));
    tap(jack(7, 8, 1));
    test_sidetone_pitch();
    open_page(Section::Audio);
    tap(plus(0, 6));
    CHECK(setting(RemoteSetting::SpeakerVolume) == 9, "speaker %d", setting(RemoteSetting::SpeakerVolume));
    device.power = true;
    run(4000);
    open_page(Section::Audio);
    run(1000);
    device.sent.clear();
    tap(plus(1, 6));
    run(500);
    CHECK(device.sent.find("EX07100006;") != std::string::npos, "the second row is the first of the radio: %s",
          device.sent.c_str());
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
    open_page(Section::MainScreen);
    device.sent.clear();
    open_page(Section::Cw);
    run(1000);
    CHECK(device.sent.find(radio::kCwClientQuestions) != std::string::npos, "the page asks %s", device.sent.c_str());
    CHECK(shows("50 WPM") && client.speed_wpm == 50, "shown as the radio has it: %s", letters().c_str());
    device.sent.clear();
    tap(plus(3, 8));
    run(1000);
    CHECK(device.sent.find("KS") == std::string::npos, "no faster than 50: %s", device.sent.c_str());
    tap(minus(3, 8));
    run(2000);
    CHECK(device.sent.find("KS040;") != std::string::npos && device.keyer_wpm == 40, "one step down: %s",
          device.sent.c_str());
    CHECK(shows("40 WPM") && client.speed_wpm == 40, "the display keys with it: %d wpm", client.speed_wpm);
    tap(minus(3, 8));
    run(2000);
    CHECK(device.keyer_wpm == 39 && shows("39 WPM") && client.speed_wpm == 39, "%d wpm", device.keyer_wpm);
    tap(plus(3, 8));
    run(2000);
    CHECK(device.keyer_wpm == 40, "%d wpm", device.keyer_wpm);

    lv_subject_set_int(&radio_lock_subject, 1);
    run(200);
    device.sent.clear();
    tap(minus(3, 8));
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

// A firmware with the USB sound card has one row more. It is asked when the settings open
void test_sidetone_to_pc() {
    show_main_screen();
    client.data.usb_sound = true;
    open_page(Section::Cw);
    const int to_pc = setting(RemoteSetting::SidetoneToPc), sidetone = setting(RemoteSetting::SidetoneVolume);
    tap(plus(6, 9));
    CHECK(setting(RemoteSetting::SidetoneToPc) == to_pc + 1, "one step up: %d", setting(RemoteSetting::SidetoneToPc));
    run(420);
    tap(minus(6, 9));
    CHECK(setting(RemoteSetting::SidetoneToPc) == to_pc, "and down: %d", setting(RemoteSetting::SidetoneToPc));
    CHECK(setting(RemoteSetting::SidetoneVolume) == sidetone, "that of the display stays");
    const int delay = setting(RemoteSetting::KeyDelayMs);
    tap(plus(7, 9));
    tap(jack(8, 9, 0));
    CHECK(setting(RemoteSetting::KeyDelayMs) == delay + 10 && setting(RemoteSetting::PaddleReverse) == 0,
          "the rows behind it: delay %d, paddle %d", setting(RemoteSetting::KeyDelayMs),
          setting(RemoteSetting::PaddleReverse));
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

// Of pages with five rows, where three options share the width of two
float cat_row_y(int row) { return 52 + (static_cast<float>(row) + 0.5f) * 84; }
Point cat_short(int row, int number) {
    const float width = (2 * kUnit + 4 - 8) / 3;
    return {kRight - 2 * kUnit - 4 + number * (width + 4) + width / 2, cat_row_y(row)};
}
Point cat_option(int row, int number) { return {kRight - (1.5f - number) * kUnit - (1 - number) * 4, cat_row_y(row)}; }
const Point kConnector2 = {232 + (kRight - 240) * 3 / 4 + 8, 104};

void test_settings_while_lost() {
    show_main_screen();
    open_page(Section::Audio);
    run(2000);
    tell(failed(RemoteReason::NoAnswer));
    run(500);
    device.sent.clear();
    tap(plus(1, 6));  // Of the radio
    CHECK(shows("Remote lost: dim keys cannot be changed"), "the page says why: %s", letters().c_str());
    CHECK(device.sent.empty(), "a row of the radio sends %s", device.sent.c_str());
    const int volume = setting(RemoteSetting::SpeakerVolume);
    tap(plus(0, 6));
    CHECK(setting(RemoteSetting::SpeakerVolume) == volume + 1, "the client's own row works");

    open_page(Section::Cw);
    const int delay = setting(RemoteSetting::KeyDelayMs);
    device.sent.clear();
    tap(plus(0, 8));
    tap(plus(3, 8));  // The keyer speed is the radio's
    tap(plus(6, 8));
    CHECK(device.sent.empty() && setting(RemoteSetting::KeyDelayMs) != delay, "CW: %s", device.sent.c_str());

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
    tap(cat_option(3, 0));
    run(500);
    CHECK(device.sent.find("UIDE0;") != std::string::npos, "the updates of ARCI: %s", device.sent.c_str());
    tap(cat_option(3, 1));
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
    client.data.settings = {0, 8, 5, 80, 0, 12, 300, 80, ui::kRemotePitchOfRadio, 0, 0};
    ui_init();
    s_main = lv_screen_active();
    remote_cw_follow();
    run(3000);

    test_cw_to_the_client();
    test_page_asks_once();
    test_audio_loss();
    test_connection();
    test_editor();
    test_rows_reach_the_client();
    test_keyer_speed();
    test_mark_and_messages();
    test_which_mark();
    test_no_touch_reaches_the_radio();
    test_an_open_filter_closes();
    test_settings_while_lost();
    test_arci_is_followed();
    test_sidetone_to_pc();

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}

// The settings of a build with the client of a radio unit: the real pages, editor, controller and subjects, touched as
// a finger does it, on top of a made-up client and the made-up rest (made_up_device). Passwords here are made up
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

#include "made_up_device.h"
#include "radio/radio_subjects.h"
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
} client;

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
float row_y(int row, int rows) { return 52 + (static_cast<float>(row) + 0.5f) * (rows > 6 ? 60.5f : 70); }
Point option(int row, int rows, int number) { return {kRight - (1.5f - number) * kUnit - (1 - number) * 4, row_y(row, rows)}; }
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
    tap(plus(3, 6));
    tap(plus(4, 6));
    tap(option(5, 6, 1));
    CHECK(setting(RemoteSetting::SidetoneVolume) == 6 && setting(RemoteSetting::KeyDelayMs) == 90 &&
              setting(RemoteSetting::PaddleReverse) == 1,
          "sidetone %d, delay %d, paddle %d", setting(RemoteSetting::SidetoneVolume), setting(RemoteSetting::KeyDelayMs),
          setting(RemoteSetting::PaddleReverse));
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
    CHECK(client.cw_calls == 0, "nothing is handed over before both are known");
    lv_subject_set_int(&radio_cw_pitch_hz_subject, -1);
    device.console = {radio::ConsoleMessage::Kind::Value, radio::Control::KeyingSpeed, 22};
    run(500);
    CHECK(client.cw_calls == 0, "the speed waits for the pitch");
    lv_subject_set_int(&radio_cw_pitch_hz_subject, 700);
    CHECK(client.cw_calls == 1 && client.speed_wpm == 22 && client.pitch_hz == 700, "%d: %d wpm %d Hz", client.cw_calls,
          client.speed_wpm, client.pitch_hz);
    lv_subject_set_int(&radio_cw_pitch_hz_subject, 700);
    lv_subject_set_int(&radio_cw_speed_subject, 22);
    CHECK(client.cw_calls == 1, "only a change is handed over");
    device.console = {radio::ConsoleMessage::Kind::Value, radio::Control::KeyingSpeed, 25};
    run(500);
    CHECK(client.cw_calls == 2 && client.speed_wpm == 25, "%d: %d wpm", client.cw_calls, client.speed_wpm);
}
}  // namespace

// ---- remote_client.h

void remote_read(ui::RemoteData &data) { data = client.data; }
void remote_refresh_status() { client.refreshes++; }

bool remote_connect(bool on) {
    (on ? client.connects_asked : client.disconnects_asked)++;
    if (!client.connects) return false;
    client.data.status = {.state = on ? RemoteState::Calling : RemoteState::Off};
    return true;
}

void remote_set(RemoteSetting setting, int value) { client.data.value(setting) = value; }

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
    client.data.settings = {0, 8, 5, 80, 0, 12, 300, 80};
    ui_init();
    s_main = lv_screen_active();
    remote_cw_follow();
    run(3000);

    test_cw_to_the_client();
    test_page_asks_once();
    test_connection();
    test_editor();
    test_rows_reach_the_client();

    if (s_failures == 0) std::printf("ok\n");
    return s_failures == 0 ? 0 : 1;
}

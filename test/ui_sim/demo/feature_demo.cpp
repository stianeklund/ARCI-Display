// Plays one scene of the video of the features on the real UI, in a build with the client of a radio unit:
// make_feature_video.py runs it and draws the knob and the captions around its pictures.
//
//     feature_demo <scene> <radio.s16> <mic.s16> <start s> <clock>
//
// The display is the firmware, the received sound goes through the real sound scope, and the meters
// follow its level, the S meter with a made-up fading. ARCI is played here by its own rules (MultiMenu, PanelUiController and MultiEncoderHandler in the
// ARCI repository): what a click of the FILTER / MULTI knob does, and how long a value stays open.
//
// The sound files are 48 kHz mono 16 bit without a header. The first filmed picture is at <start> seconds of the radio's
// file; what is played before that fills the waterfall. On transmit the microphone's file is taken from its beginning.
// The sound is only drawn: the video is silent.
//
// Each picture goes to stdout: one line of JSON, then the pixels in RGB565 when "new" is 1. The time is simulated, so
// every run gives the same pictures. It fails when the screen did not do what a caption says.
#include <fcntl.h>
#include <io.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "made_up_device.h"
#include "main_screen/large_filter_layout.h"
#include "main_screen/layout.h"
#include "main_screen/main_screen.h"
#include "main_screen/top_layout.h"
#include "main_view_filter.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "remote/remote_client.h"
#include "remote/remote_cw.h"
#include "screen.h"
#include "screensaver.h"
#include "ui.h"
#include "waterfall_board.h"

namespace {

constexpr uint32_t kFps = 60;
constexpr uint32_t kSamplesPerMs = board_audio::kSampleRateHz / 1000;
constexpr uint32_t kBlockMs = board_audio::kBlockUs / 1000;
constexpr uint32_t kMeterMs = 60;
constexpr uint32_t kArciClosesMs = 5000;    // UI_TIMEOUT_DEFAULT_US of ARCI
constexpr uint32_t kFilterClosesMs = 2000;  // radio::TurnedFilter::kTurnedMs
constexpr uint32_t kCwWidthHz = 2500;

// ---- The made-up client of the radio unit

ui::RemoteData s_remote = {.status = {.state = ui::RemoteState::Connected},
                           .settings = {0, 8, 5, 80, 0, 12, 300, 80, ui::kRemotePitchOfRadio, 0, 0, 0, 100, 20}};
lv_subject_t s_remote_subject;

// ---- What the run has

std::vector<int16_t> s_radio, s_mic;
size_t s_at = 0;        // The next sample of the sound
size_t s_mic_from = 0;  // Where in it the microphone's sound begins
bool s_playing = false;
bool s_sending = false;
float s_level_db = 0;

bool s_filming = false;
bool s_jumped = false;  // The next picture does not follow on the one before
uint32_t s_filmed_ms = 0, s_frames = 0;
std::vector<uint16_t> s_last;
time_t s_clock = 0;  // The time of day at the first picture
int s_failures = 0;

lv_obj_t *s_main = nullptr;

struct Knob {
    float outer = 0, inner = 0;  // Degrees, as drawn
    float outer_wanted = 0, inner_wanted = 0;
    bool down = false, held = false;
    uint32_t outer_at = 0, inner_at = 0;  // The last click
} s_knob;
uint32_t s_filter_turned_at = 0;
struct Finger {
    bool shown = false;
    int x = 0, y = 0;
} s_finger;

std::string s_title, s_text, s_tag;
bool s_still = false;    // The next picture is the one of this caption
bool s_stilled = true;  // This caption has one

[[noreturn]] void fail(const std::string &what) {
    std::fprintf(stderr, "FAILED: %s\n", what.c_str());
    std::exit(1);
}

void expect(bool good, const char *what) {
    if (good) return;
    std::fprintf(stderr, "FAILED at %.1f s of the scene: %s\n", s_filmed_ms / 1000.0, what);
    s_failures++;
}

template <typename T>
void post(lv_subject_t &subject, const T &value) {
    *static_cast<T *>(const_cast<void *>(lv_subject_get_pointer(&subject))) = value;
    lv_subject_notify(&subject);
}
void set(lv_subject_t &subject, int value) { lv_subject_set_int(&subject, value); }
int get(lv_subject_t &subject) { return lv_subject_get_int(&subject); }

bool settings_open() { return lv_screen_active() != s_main; }
bool strip_open() { return !settings_open() && !lv_obj_is_hidden(lv_obj_get_child(s_main, -3)); }
bool ruler_open() { return !settings_open() && !lv_obj_is_hidden(lv_obj_get_child(s_main, -2)); }

void frequencies(uint32_t a, uint32_t b) {
    post(radio_vfo_consolidated_subject, radio::VfoState{.a_hz = a, .b_hz = b, .split_known = true});
}

uint32_t main_frequency() {
    return static_cast<const radio::VfoState *>(lv_subject_get_pointer(&radio_vfo_consolidated_subject))->a_hz;
}

// Whether the settings, or the top panel of the main screen, have this text, spaces left out. All of the main screen
// would be drawn over the waterfall
bool shows(std::string text) {
    sim_letter_count = 0;
    lv_area_t area = ui::to_px({0, 0, ui::kWidth, settings_open() ? ui::kHeight : ui::main_layout::kTopPanelHeight});
    lv_obj_invalidate_area(lv_screen_active(), &area);
    sim_refresh_us();
    std::vector<sim_letter_t> all(sim_letters, sim_letters + sim_letter_count);
    std::ranges::sort(all, {}, [](const sim_letter_t &letter) { return std::pair(letter.at.y, letter.at.x); });
    std::string seen;
    for (const sim_letter_t &letter : all) {
        if (letter.code > ' ' && letter.code < 128) seen += static_cast<char>(letter.code);
    }
    std::erase(text, ' ');
    return seen.find(text) != std::string::npos;
}

// ---- ARCI

class Arci {
public:
    bool open() const { return open_; }
    uint32_t left_ms() const {
        const uint32_t gone = lv_tick_elaps(since_);
        return open_ && gone < kArciClosesMs ? kArciClosesMs - gone : 0;
    }
    int value(radio::Control control) const { return items_[index_of(control)].value; }
    radio::Control item() const { return items_[item_].control; }

    void open_menu() { show(available(item_) ? item_ : 0); }
    void close() {
        open_ = false;
        device.console = {.kind = radio::ConsoleMessage::Kind::Close};
    }
    void select(int clicks) {
        const int way = clicks < 0 ? -1 : 1;
        int at = item_;
        for (int next = at + way; clicks != 0 && next >= 0 && next < kItems; next += way) {
            if (available(next)) at = next, clicks -= way;
        }
        show(at);
    }
    void turn(int clicks) {
        Item &item = items_[item_];
        item.value = std::clamp(item.value + clicks * item.step, item.min, item.max);
        show(item_);
    }
    // What the display sent, as ARCI and the radio behind it take it
    void run() {
        if (open_ && lv_tick_elaps(since_) >= kArciClosesMs) close();
        std::string one;
        for (const char c : std::exchange(device.sent, {})) {
            one += c;
            if (c == ';') hear(std::exchange(one, {}));
        }
    }

private:
    struct Item {
        radio::Control control;
        int value, min, max, step;
    };
    static constexpr int kItems = 5;  // Of SSB without speech processor and manual notch

    int index_of(radio::Control control) const {
        return static_cast<int>(std::ranges::find(items_, control, &Item::control) - items_);
    }
    static bool available(int item) {
        if (item == 2) return get(radio_nr_subject) == 1;
        if (item == 3) return get(radio_nr_subject) == 2;
        return item != 4 || get(radio_nb_subject) != 0;
    }
    void show(int item) {
        item_ = item, open_ = true, since_ = lv_tick_get();
        device.console = {radio::ConsoleMessage::Kind::Value, items_[item].control, static_cast<int16_t>(items_[item].value)};
    }
    void hear(const std::string &frame) {
        if (frame == "UIMN0;") close();
        if (frame == "UIRL;") show(2);
        if (frame == "UIRS;") show(3);
        if (frame == "UINL;") show(4);
        if (frame.starts_with("NR") && frame.size() == 4) set(radio_nr_subject, frame[2] - '0');
        if (frame.starts_with("BU") && frame.size() > 3) frequencies(21'295'000, 21'300'000);
        const bool number = frame.size() > 3 && frame[2] >= '0' && frame[2] <= '9';
        if (frame.starts_with("SH") && number) set(radio_sh_filter_subject, std::atoi(frame.c_str() + 2));
        if (frame.starts_with("SL") && number) set(radio_sl_filter_subject, std::atoi(frame.c_str() + 2));
        if (frame.starts_with("FW") && number) set(radio_cw_bandwidth_subject, std::atoi(frame.c_str() + 2));
        if (frame.starts_with("IS") && frame.size() > 4) set(radio_cw_shift_hz_subject, std::atoi(frame.c_str() + 3));
    }

    Item items_[kItems] = {{radio::Control::Power, 50, 5, 100, 5},     {radio::Control::TxMonitor, 6, 0, 20, 1},
                           {radio::Control::Nr1Level, 4, 1, 10, 1},    {radio::Control::Nr2Speed, 3, 0, 9, 1},
                           {radio::Control::NbLevel, 5, 1, 10, 1}};
    int item_ = 0;
    bool open_ = false;
    uint32_t since_ = 0;
} s_arci;

// ---- The sound, as the audio task takes it, and the meters

board_audio::Block block_of(const std::vector<int16_t> &sound, size_t at) {
    board_audio::Block block{};
    if (at + block.size() > sound.size()) fail("the sound ends too early");
    std::copy_n(sound.begin() + static_cast<ptrdiff_t>(at), block.size(), block.begin());
    return block;
}

void play_block() {
    const board_audio::Block radio = block_of(s_radio, s_at);
    const board_audio::Block microphone = s_sending ? block_of(s_mic, s_at - s_mic_from) : board_audio::Block{};
    s_at += radio.size();
    board_sound(radio, microphone, s_sending);
}

void meters() {
    const std::vector<int16_t> &sound = s_sending ? s_mic : s_radio;
    const size_t count = 50 * kSamplesPerMs;
    const size_t at = s_sending ? s_at - s_mic_from : s_at;
    if (at < count || at > sound.size()) return;
    double sum = 0;
    for (size_t i = at - count; i < at; i++) sum += static_cast<double>(sound[i]) * sound[i];
    const float db = static_cast<float>(10 * std::log10(sum / count + 1));
    s_level_db = std::max(db, s_level_db - 1.5f);  // Up at once, down slowly
    const auto dots = [](float value) { return std::clamp(static_cast<int>(std::lround(value)), 0, 27); };
    using Kind = radio::RadioEvent::Kind;
    if (!s_sending) {
        // The recordings have an even level. A station fades
        const float seconds = static_cast<float>(s_at) / board_audio::kSampleRateHz;
        const float fading = 4.5f * std::sin(seconds / 4.1f) + 2.5f * std::sin(seconds / 1.3f);
        device.event(Kind::MainMeter, dots(12 + (s_level_db - 52) * 1.1f + fading));
        return;
    }
    const int power = dots((s_level_db - 52) * 1.1f);
    device.event(Kind::MainMeter, power);
    device.event(Kind::Swr, power > 2 ? 4 : 0);
    device.event(Kind::Alc, dots(power * 0.6f));
}

// ---- Time

float approach(float from, float to) { return from + (to - from) * 0.03f; }  // In a ms

void film() {
    const auto now = picture();
    const bool changed = now != s_last;
    uint32_t left = s_arci.left_ms(), whole = kArciClosesMs;
    if (left == 0 && ruler_open() && !strip_open()) {
        whole = kFilterClosesMs;
        left = whole - std::min(whole, lv_tick_elaps(s_filter_turned_at));
    }
    const auto lit = [](uint32_t at) { return at != 0 && lv_tick_elaps(at) < 260; };
    std::printf("{\"new\":%d,\"outer\":%.2f,\"inner\":%.2f,\"outer_lit\":%d,\"inner_lit\":%d,\"down\":%d,\"held\":%d,"
                "\"left\":%u,\"whole\":%u,\"finger\":%d,\"x\":%d,\"y\":%d,\"waterfall\":%d,\"voice\":%d,\"still\":%d,\"jump\":%d,"
                "\"title\":\"%s\",\"text\":\"%s\",\"tag\":\"%s\"}\n",
                changed, s_knob.outer, s_knob.inner, lit(s_knob.outer_at), lit(s_knob.inner_at), s_knob.down, s_knob.held,
                left, whole, s_finger.shown, s_finger.x, s_finger.y, get(radio_waterfall_subject) != 0, s_sending, s_still,
                s_jumped,
                s_title.c_str(), s_text.c_str(), s_tag.c_str());
    if (changed) std::fwrite(now.data(), 2, now.size(), stdout);
    s_last = now;
    s_still = s_jumped = false;
    s_frames++;
}

void wait(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i++) {
        sim_run(1);
        const uint32_t now = lv_tick_get();
        if (now % 20 == 0) device.answer(), s_arci.run();
        if (s_playing && now % kBlockMs == 0) play_block();
        if (now % kMeterMs == 0) {
            if (s_playing) meters();
            else device.event(radio::RadioEvent::Kind::MainMeter, 12);
        }
        s_knob.outer = approach(s_knob.outer, s_knob.outer_wanted);
        s_knob.inner = approach(s_knob.inner, s_knob.inner_wanted);
        if (s_filming && s_filmed_ms++ * kFps >= s_frames * 1000) film();
    }
}

// Some time that is not in the video ends
void film_again() { s_filming = s_jumped = true; }

void say(const char *title, const char *text) {
    expect(s_stilled, "the caption before has no still");
    s_title = title, s_text = text, s_stilled = false;
}
void still() {
    s_still = s_stilled = true;
    wait(34);
}

// ---- The hand

using Event = radio::KnobEvent::Kind;
void tell_display(Event kind, int clicks = 0) { device.knob.push_back({kind, static_cast<int8_t>(clicks), lv_tick_get()}); }

bool listening() { return listening_edges().has_value(); }

void turn_filter(lv_subject_t &subject, int clicks, int highest) {
    set(subject, std::clamp(get(subject) + clicks, 0, highest));
    s_filter_turned_at = lv_tick_get();
}
void click_shift(int way) {
    if (settings_open() || (strip_open() && !s_arci.open())) return tell_display(Event::Shift, way);
    if (s_arci.open()) return s_arci.turn(way);
    if (listening()) {
        s_filter_turned_at = lv_tick_get();
        return tell_display(Event::Shift, way);
    }
    turn_filter(radio_sh_filter_subject, way, 13);
}
void click_width(int way) {
    if (settings_open() || strip_open()) return tell_display(Event::Width, way);
    if (s_arci.open()) return s_arci.select(way);
    if (listening()) {
        s_filter_turned_at = lv_tick_get();
        return tell_display(Event::Width, way);
    }
    turn_filter(radio_sl_filter_subject, way, 11);
}
void shift(int clicks, uint32_t apart_ms) {
    for (int i = 0; i < std::abs(clicks); i++) {
        s_knob.inner_wanted += clicks < 0 ? -18.0f : 18.0f;
        s_knob.inner_at = lv_tick_get();
        click_shift(clicks < 0 ? -1 : 1);
        wait(apart_ms);
    }
}
void width(int clicks, uint32_t apart_ms) {
    for (int i = 0; i < std::abs(clicks); i++) {
        s_knob.outer_wanted += clicks < 0 ? -18.0f : 18.0f;
        s_knob.outer_at = lv_tick_get();
        click_width(clicks < 0 ? -1 : 1);
        wait(apart_ms);
    }
}
void push() {
    s_knob.down = true;
    wait(170);
    s_knob.down = false;
    if (settings_open() || strip_open()) tell_display(Event::Push);
    else if (s_arci.open()) s_arci.close();
    else s_arci.open_menu();
    wait(130);
}
void hold() {  // Only used where the display has the knob
    s_knob.down = s_knob.held = true;
    wait(500);
    tell_display(Event::Hold);
    wait(250);
    s_knob.down = s_knob.held = false;
}
void tap(float x, float y) {
    s_finger = {true, ui::px(x), ui::px(y)};
    wait(170);
    sim_touch(true, s_finger.x, s_finger.y);
    wait(90);
    sim_touch(false, s_finger.x, s_finger.y);
    wait(140);
    s_finger.shown = false;
}
float middle_of(int column) { return ui::main_layout::column_x(column) + ui::main_layout::kColumnPitch / 2; }
bool large_meter() { return get(radio_meters_at_top_subject) == static_cast<int>(ui::MetersAtTop::OneLarge); }
void tap_gear() { tap(large_meter() ? ui::top_layout::half::kGearX + 10 : ui::kWidth - 20, 20); }

// ---- The radio

// Names that say nothing about a station
void antennas() {
    antenna_system_state_t state = {};
    constexpr const char *kNames[] = {"Dipole", "Vertical", "Yagi"};
    for (int i = 0; i < 3; i++) {
        state.antennas[i].available = true;
        std::snprintf(state.antennas[i].name, ANTENNA_NAME_MAX_LENGTH, "%s", kNames[i]);
    }
    state.active_antenna = 1;
    state.reported = true;
    post(radio_antenna_state_subject, state);
}

void mode(int number) {
    kenwood_if_data_t data = {};
    data.mode = number;
    post(radio_if_data_subject, data);
}

// USB with the cuts SL and SH: 200 to 2800 Hz, or to 3000 Hz for the digital modes
void usb(uint32_t hz, bool data) {
    mode(2);
    set(radio_data_mode_subject, data ? 1 : 0);
    set(radio_sh_filter_subject, data ? 10 : 9);
    set(radio_sl_filter_subject, 3);
    frequencies(hz, hz + 5000);
}

// The display and ARCI start, the radio is there in SSB. saved: what the user has chosen before
void start(const user_settings_t &saved) {
    start_display();
    expect(radio_subjects_init() == ESP_OK, "the subjects");
    device.saved = saved;
    device.menus[40] = 7;  // CW pitch 650 Hz
    device.set_macro(1, 1, "20M FT8", "FA00014074000|MD2|DA1");
    device.set_macro(2, 2, "40M FT8", "FA00007074000|MD2|DA1");
    device.set_macro(3, 3, "30M CW", "FA00010115000|MD3");
    device.set_macro(4, 4, "CQ CALL", "KY CQ CQ");
    device.set_macro(5, 5, "TNX 73", "KY TNX 73");
    lv_subject_init_pointer(&s_remote_subject, &s_remote.status);
    board_start(sim_pixels, ui::kScreenWidthPx, ui::kScreenHeightPx);
    ui_init();
    remote_cw_follow();
    expect(screensaver_init() == ESP_OK, "the screensaver");
    s_main = lv_screen_active();
    wait(1000);
    mode(2);
    const std::pair<lv_subject_t *, int> kValues[] = {
        {&radio_data_mode_subject, 0}, {&radio_sh_filter_subject, 9}, {&radio_sl_filter_subject, 3}, {&radio_filter_subject, 1},
        {&radio_agc_subject, 1},       {&radio_vox_subject, 0},       {&radio_proc_subject, 0},      {&radio_at_status_subject, 3},
        {&radio_preamp_subject, 1},    {&radio_att_subject, 0},       {&radio_notch_subject, 0},     {&radio_nr_subject, 1},
        {&radio_nb_subject, 1},        {&radio_af_gain_subject, 115}, {&radio_rf_gain_subject, 255}, {&radio_antenna_select_subject, 0},
        {&radio_lock_subject, 0}};
    for (const auto &[subject, value] : kValues) set(*subject, value);
    antennas();
    frequencies(14'195'000, 14'200'000);
    wait(13'000);
}

// From here on the sound runs, and preroll_ms later it is filmed, at start_s of the radio's sound
void play(double start_s, uint32_t preroll_ms) {
    const double from = start_s - preroll_ms / 1000.0;
    if (from < 0) fail("the sound would begin before its file");
    s_at = static_cast<size_t>(from * board_audio::kSampleRateHz);
    s_playing = true;
    wait(preroll_ms);
    s_filming = true;
}

// The minute before, for the history of the S meter
void hear_a_minute() {
    s_at = 0;
    s_playing = true;
    wait(58'000);
}

// ---- The scenes

user_settings_t as_new() {
    user_settings_t saved = {.ai_mode = AI_MODE_ON, .smeter_averaging_enabled = true, .wake_on_tx_enabled = true,
                             .solid_filter_graph_enabled = true, .meters_at_top = ui::MetersAtTop::Three,
                             .key_names_shown = ui::KeyNamesShown::Press, .brightness = 200,
                             .screensaver_timeout = SCREENSAVER_5_MIN};
    saved.peak_hold_duration_ms = 100;
    saved.sound_contrast = ui::kSoundContrastDefault;
    saved.sound_flatten = ui::SoundFlatten::Auto;
    saved.listen_usb = ui::ListenSound::Wide;
    saved.listen_view = ui::ListenView::Wide;
    return saved;
}

// As the scenes of the settings leave it
user_settings_t large_waterfall() {
    user_settings_t saved = as_new();
    saved.meters_at_top = ui::MetersAtTop::OneLarge;
    saved.waterfall = ui::Waterfall::Large;
    saved.sound_colors = ui::SoundColors::Classic;
    return saved;
}

// The knob and the choices on the main screen
void knob_scene(double start_s) {
    start(as_new());
    play(start_s, 2000);

    say("ARCI-Display", "A 5-inch touch display for the Kenwood TS-590SG. It shows the radio live.");
    wait(2800);
    expect(!settings_open() && !large_meter() && get(radio_waterfall_subject) == 0, "three meters, no waterfall");
    still();
    wait(1200);

    say("The FILTER / MULTI knob", "SHIFT/WIDTH on older fronts. In SSB, SHIFT, the inner knob, moves the high cut.");
    wait(1300);
    shift(-4, 280);
    expect(ruler_open() && get(radio_sh_filter_subject) == 5, "SHIFT moves the high cut, the filter opens");
    still();
    wait(700);
    shift(4, 200);

    say("WIDTH moves the low cut", "The large filter opens as you turn, and closes by itself 2 seconds later.");
    width(3, 350);
    expect(ruler_open() && get(radio_sl_filter_subject) == 6, "WIDTH moves the low cut");
    wait(400);
    still();
    width(-3, 250);
    wait(2500);
    expect(!ruler_open(), "the filter closes by itself");

    say("Push: the MULTI menu", "WIDTH takes the item, SHIFT changes the value. Only what applies now is offered.");
    push();
    wait(900);
    expect(s_arci.open() && s_arci.item() == radio::Control::Power, "a push opens the menu");
    shift(5, 220);
    expect(s_arci.value(radio::Control::Power) == 75, "SHIFT changes the value");
    wait(600);
    width(2, 750);
    expect(s_arci.item() == radio::Control::Nr1Level, "WIDTH takes the item");
    shift(3, 220);
    wait(400);
    still();
    wait(500);
    push();
    wait(700);
    expect(!s_arci.open() && !radio_model().open_in_arci(), "a push closes the menu");

    say("Touch: tap NR", "The choices open in a strip, and the knob works in it: WIDTH the option, SHIFT its level.");
    wait(500);
    tap(middle_of(static_cast<int>(ui::FunctionKey::NoiseReduction)), 125);
    wait(1000);
    expect(strip_open(), "NR opens");
    width(1, 1100);
    expect(get(radio_nr_subject) == 2 && s_arci.item() == radio::Control::Nr2Speed, "NR2 with its level");
    shift(3, 280);
    expect(s_arci.value(radio::Control::Nr2Speed) == 6, "SHIFT turns the level");
    wait(300);
    still();
    wait(300);
    push();
    wait(700);
    expect(!strip_open() && !s_arci.open(), "a push closes the strip");

    say("BAND: turning only marks", "WIDTH moves the amber bar. Nothing is sent yet.");
    tap(middle_of(2), 405);  // BAND, behind the two columns of MODE
    wait(700);
    width(2, 700);
    wait(400);
    expect(strip_open() && main_frequency() == 14'195'000, "turning does not change the band");
    still();
    wait(300);

    say("A push changes the band", "From 20 m to 15 m, only after the push.");
    push();
    wait(2300);
    expect(!strip_open() && main_frequency() == 21'295'000, "a push changes the band");
    still();
}

// The settings by the knob: one large meter, then the waterfall SMALL
void settings_scene(double start_s) {
    start(as_new());
    // As the scene before leaves the radio
    set(radio_nr_subject, 2);
    frequencies(21'295'000, 21'300'000);
    hear_a_minute();
    play(start_s, 2000);

    say("Settings, by the knob", "After a tap on the gear, WIDTH goes through the menu.");
    wait(700);
    tap_gear();
    wait(700);
    expect(settings_open() && shows("Meter layout"), "the gear opens the settings");
    width(3, 450);
    expect(shows("Noise cleaning"), "WIDTH goes to the page Waterfall");
    wait(200);
    width(-3, 350);
    wait(300);
    expect(shows("Meter layout"), "and back to Display");
    still();

    say("A push goes into the page", "WIDTH takes the row, SHIFT changes it. The amber bar shows where you are.");
    push();
    wait(600);
    width(7, 300);
    wait(300);
    shift(-1, 300);
    wait(700);
    expect(device.saved.meters_at_top == ui::MetersAtTop::OneLarge, "one large meter");
    still();
    wait(300);

    say("Hold: back to the menu", "One large meter is chosen.");
    hold();
    wait(700);
    expect(settings_open(), "the first hold goes to the menu");
    still();
    wait(300);

    say("On to the page Waterfall", "WIDTH to the page, a push into it, SHIFT to SMALL.");
    width(3, 450);
    wait(300);
    push();
    wait(600);
    shift(1, 300);
    wait(900);
    expect(device.saved.waterfall == ui::Waterfall::Small && shows("Noise cleaning"), "waterfall SMALL");
    still();

    say("Hold twice: back", "Now with the waterfall. It shows the received audio, not the band.");
    hold();
    wait(400);
    hold();
    wait(200);
    expect(!settings_open() && get(radio_waterfall_subject) == static_cast<int>(ui::Waterfall::Small),
           "back on the main screen with the waterfall");
    wait(2800);
    still();
    wait(400);

    // The same moment of the sound, without the waterfall and with it
    const size_t from = s_at;
    const float level = s_level_db;
    s_filming = false;
    set(radio_waterfall_subject, static_cast<int>(ui::Waterfall::Off));
    s_at = from - 2000 * kSamplesPerMs;
    wait(2000);
    s_level_db = level;
    film_again();
    s_tag = "Without";
    say("Without the waterfall", "The same screen with Waterfall OFF: the frequency is large.");
    wait(1500);
    expect(get(radio_waterfall_subject) == 0, "waterfall off");
    still();
    wait(900);

    s_filming = false;
    set(radio_waterfall_subject, static_cast<int>(ui::Waterfall::Small));
    s_at = from - 12'000 * kSamplesPerMs;
    wait(12'000);
    s_level_db = level;
    film_again();
    s_tag = "With";
    say("With the waterfall", "SMALL: the frequency moves up and gets smaller, the received audio stands below it.");
    wait(1500);
    expect(get(radio_waterfall_subject) == static_cast<int>(ui::Waterfall::Small), "waterfall SMALL");
    still();
    wait(2300);
}

// What stands beside the filter: the signal of the last minute, or the last transmission
void beside_scene(double start_s) {
    user_settings_t saved = as_new();
    saved.meters_at_top = ui::MetersAtTop::OneLarge;
    saved.waterfall = ui::Waterfall::Small;
    start(saved);
    set(radio_nr_subject, 2);
    frequencies(21'295'000, 21'300'000);
    hear_a_minute();
    play(start_s, 12'000);
    const auto beside = [] { return static_cast<ui::BesideFilter>(get(radio_beside_filter_subject)); };

    say("SIGNAL: the last minute", "With one large meter, beside the filter: the S meter, one bar for each second.");
    wait(3200);
    expect(beside() == ui::BesideFilter::Signal && shows("1 min"), "the history of the signal");
    still();
    wait(1000);

    say("It waits while you transmit", "ALC and SWR take its place. Then the signal from before is still there.");
    wait(500);
    s_sending = true;
    s_mic_from = s_at;
    s_level_db = 0;
    device.event(radio::RadioEvent::Kind::Tx);
    wait(3000);
    expect(radio_model().transmit().transmitting() && !shows("1 min"), "transmitting");
    s_sending = false;
    s_level_db = 0;
    device.event(radio::RadioEvent::Kind::Rx);
    wait(2200);
    expect(!radio_model().transmit().transmitting() && shows("1 min"), "the history is back");
    still();
    wait(800);

    say("Or LAST TX", "In the settings, Display: Beside the filter.");
    tap_gear();
    wait(600);
    expect(settings_open() && shows("Beside the filter"), "the page Display");
    push();
    wait(400);
    width(8, 220);
    wait(300);
    shift(1, 300);
    wait(900);
    expect(device.saved.beside_filter == ui::BesideFilter::LastTx, "LAST TX is chosen");
    still();
    wait(300);
    hold();
    wait(300);
    hold();
    wait(200);

    say("LAST TX: power and SWR", "Those of your last transmission stay readable while you listen.");
    wait(2500);
    expect(!settings_open() && shows("LAST TX") && radio_model().last_transmission().has_value(), "the last transmission");
    still();
    wait(1500);
}

void ft8_scene(double start_s) {
    user_settings_t saved = as_new();
    saved.meters_at_top = ui::MetersAtTop::OneLarge;
    saved.waterfall = ui::Waterfall::Small;
    start(saved);
    usb(7'074'000, true);
    // The settings remember their page and row, as the scene before leaves them
    tap_gear();
    wait(500);
    width(3, 400);
    push();
    wait(300);
    hold();
    wait(300);
    hold();
    expect(!settings_open(), "the settings are closed");
    hear_a_minute();
    play(start_s, 12'000);

    say("FT8 on 40 m", "The received audio: each signal stands at its pitch.");
    wait(2000);
    still();
    wait(600);

    say("Settings again: LARGE, CLASSIC", "The page opens where you left it. SHIFT changes, WIDTH takes the row.");
    tap_gear();
    wait(800);
    expect(settings_open() && shows("Noise cleaning"), "the page Waterfall again");
    push();
    wait(500);
    shift(1, 300);
    wait(700);
    expect(device.saved.waterfall == ui::Waterfall::Large, "waterfall LARGE");
    width(2, 400);
    wait(200);
    shift(1, 300);
    wait(900);
    expect(device.saved.sound_colors == ui::SoundColors::Classic, "colors CLASSIC");
    still();
    wait(300);
    hold();
    wait(300);
    hold();
    expect(!settings_open(), "the settings are closed");

    s_filming = false;  // The new waterfall begins empty: 8 seconds on, when it is full
    wait(8000);
    film_again();
    say("Waterfall LARGE, colors CLASSIC", "The frequency moves to the top, the waterfall gets more room. Its noise is dark blue.");
    wait(3000);
    still();
    wait(2600);
}

void cw_scene(double start_s) {
    start(large_waterfall());
    mode(3);
    set(radio_cw_bandwidth_subject, kCwWidthHz);
    set(radio_cw_pitch_hz_subject, 650);
    set(radio_cw_shift_hz_subject, 650);
    set(radio_nr_subject, 0);
    set(radio_data_mode_subject, 0);
    frequencies(14'025'300, 14'030'000);
    play(start_s, 12'000);

    say("CW with a wide filter", "The radio's filter is 2.5 kHz wide: all of it is heard, and on the screen.");
    wait(2200);
    expect(get(radio_cw_bandwidth_subject) == static_cast<int>(kCwWidthHz) && !listening(), "a wide filter");
    still();
    wait(600);

    say("LISTEN", "A second filter, in the display's own audio. The radio stays wide.");
    tap(ui::top_layout::half::kRightX + 40, ui::top_layout::half::kRowY);  // The filter's name
    wait(700);
    expect(strip_open(), "the filter opens");
    tap(ui::LargeFilterLayout::kListenX + ui::LargeFilterLayout::kListenWidth / 2, ui::main_layout::kBottomRowY + 72);
    wait(900);
    expect(listening(), "LISTEN is on");
    still();
    wait(500);
    tap(ui::kWidth - 50, 440);  // CLOSE
    wait(300);

    say("WIDTH narrows what you hear", "The radio stays at 2.5 kHz. The spectrum grays out what you do not hear.");
    width(-8, 420);
    const auto heard = listening_edges();
    expect(heard && heard->high_hz - heard->low_hz == 300, "300 Hz are heard");
    expect(get(radio_cw_bandwidth_subject) == static_cast<int>(kCwWidthHz), "the radio stays wide");
    wait(3600);
    expect(!ruler_open(), "the waterfall is back");
    still();
    wait(600);
}

void transmit_scene(double start_s) {
    user_settings_t saved = large_waterfall();
    saved.tx_wave_enabled = true;
    start(saved);
    usb(14'195'000, false);
    play(start_s, 12'000);

    say("TX waveform ON", "Receiving, the spectrum stands above the waterfall.");
    wait(1500);
    expect(get(radio_tx_wave_subject) == 1, "the TX waveform is on");
    still();
    wait(500);

    s_sending = true;
    s_mic_from = s_at;
    s_level_db = 0;
    device.event(radio::RadioEvent::Kind::Tx);
    say("Transmit: your audio as a waveform", "The audio that is sent goes on into the same waterfall.");
    wait(4500);
    expect(radio_model().transmit().transmitting(), "transmitting");
    still();
    wait(2000);
}

}  // namespace

// The UI takes the time of day from the C library, which is a DLL here. The address the linker would take from it is
// replaced, so that the clock of the screen runs with the video
extern "C" {
static __time64_t simulated_time(__time64_t *out) {
    const __time64_t now = s_clock + s_filmed_ms / 1000;
    if (out != nullptr) *out = now;
    return now;
}
__time64_t (*__imp__time64)(__time64_t *) = simulated_time;
}

// ---- remote_client.h

void remote_read(ui::RemoteData &data) { data = s_remote; }
void remote_refresh_status() {}
ui::RemoteStatus remote_status() { return s_remote.status; }
void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    lv_subject_add_observer_obj(&s_remote_subject, callback, owner, nullptr);
}
bool remote_connect(bool) { return false; }
void remote_set(ui::RemoteSetting setting, int value) { s_remote.value(setting) = value; }
void remote_follow_arci(bool, bool) {}
bool remote_select_profile(int) { return false; }
bool remote_save_profile(int, const ui::RemoteProfile &, const char *) { return false; }
void remote_set_cw(int, int) {}
void remote_listen(uint16_t, uint16_t) {}
void remote_listen_off() {}
void remote_listen_outputs(bool, bool) {}

int main(int argc, char **argv) {
    if (argc != 6) fail("5 arguments are wanted, see the top of feature_demo.cpp");
    _setmode(_fileno(stdout), _O_BINARY);
    const auto load = [](const char *path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) fail(std::string("cannot read ") + path);
        std::vector<int16_t> sound(static_cast<size_t>(file.tellg()) / sizeof(int16_t));
        file.seekg(0);
        file.read(reinterpret_cast<char *>(sound.data()), static_cast<std::streamsize>(sound.size() * sizeof(int16_t)));
        return sound;
    };
    const std::string scene = argv[1];
    s_radio = load(argv[2]);
    s_mic = load(argv[3]);
    const double start_s = std::atof(argv[4]);
    s_clock = static_cast<time_t>(std::atoll(argv[5]));

    constexpr std::pair<const char *, void (*)(double)> kScenes[] = {{"knob", knob_scene},
                                                                     {"settings", settings_scene},
                                                                     {"beside", beside_scene},
                                                                     {"ft8", ft8_scene},
                                                                     {"cw", cw_scene},
                                                                     {"transmit", transmit_scene}};
    const auto found = std::ranges::find_if(kScenes, [&scene](const auto &one) { return scene == one.first; });
    if (found == std::end(kScenes)) fail("no scene " + scene);
    found->second(start_s);
    expect(s_stilled, "the last caption has no still");
    std::fprintf(stderr, "%s: %u pictures, %.1f s, %d failures\n", scene.c_str(), s_frames,
                 static_cast<double>(s_frames) / kFps, s_failures);
    return s_failures == 0 ? 0 : 1;
}

// Every strip on the real state of the radio: what opens and closes it, and what each of its options sends.
#include "model/main_view_bench.h"

#include <cstring>
#include <functional>
#include <optional>
#include <vector>

#include "main_screen/strip_choices.h"
#include "model/growth.h"

namespace {

struct Key {
    const char *name;  // On the strip
    const char *state;  // In states/
    ui::Point at;
    const char *opens_with = "";  // The level for ARCI
    bool stays_on_air = false;
};
constexpr ui::Point kFrequency = {ui::kWidth / 2, 220}, kFilter = {ui::top_layout::kFilterX + 40, 50};
const std::vector<Key> kKeys = {
    {"MODE", "Choose_mode", place_of(BottomKey::Mode)},
    {"AGC", "Choose_AGC", place_of(BottomKey::Agc), "", true},
    {"NR", "Choose_NR", place_of(FunctionKey::NoiseReduction), "UIRL;", true},
    {"NB", "Choose_NB", place_of(FunctionKey::NoiseBlanker), "UINL;", true},
    {"NOTCH", "Choose_notch", place_of(FunctionKey::Notch), "", true},
    {"FILTER", "Filter_by_touch", kFilter, "", true},
    {"BAND", "Choose_band", place_of(BottomKey::Band)},
    {"BAND", "Choose_band", kFrequency},
    {"TUNER", "Choose_tuner", place_of(FunctionKey::Tuner), "", true},
    {"ANTENNA", "Choose_antenna", place_of(BottomKey::Antenna)},
};
const Key &key(const char *name) {
    return *std::find_if(kKeys.begin(), kKeys.end(), [name](const Key &k) { return std::strcmp(k.name, name) == 0; });
}

void touch(ui::Point at) { tap(at.x, at.y); }

// ---- What can be touched in the strip

struct Strip {
    std::vector<ui::Point> options;  // In rows
    std::optional<ui::Point> extra;
};

Strip strip_now() {
    static std::vector<ui::Rect> areas;
    areas.clear();
    const auto find = [](lv_obj_t *obj, void *) {
        if (lv_obj_is_hidden(obj)) return LV_OBJ_TREE_WALK_SKIP_CHILDREN;
        lv_area_t area;
        lv_obj_get_click_area(obj, &area);
        const ui::Rect at = {area.x1 / ui::kScale, area.y1 / ui::kScale, lv_area_get_width(&area) / ui::kScale,
                             lv_area_get_height(&area) / ui::kScale};
        const bool option = lv_obj_is_clickable(obj) && at.w < 400 && at.x + at.w < ui::kWidth - 100;
        if (option) areas.push_back(at);
        return LV_OBJ_TREE_WALK_NEXT;
    };
    // On top of everything is what makes the strip ignore touch, then the large filter with its keys, then the strip
    for (const int place : {-3, -2}) lv_obj_tree_walk(lv_obj_get_child(s_screen, place), find, nullptr);
    std::sort(areas.begin(), areas.end(), [](const ui::Rect &a, const ui::Rect &b) {
        return std::abs(a.y - b.y) > 4 ? a.y < b.y : a.x < b.x;
    });
    Strip result;
    const auto middle = [](const ui::Rect &r) { return ui::Point{r.x + r.w / 2, r.y + r.h / 2}; };
    const float lowest = areas.empty() ? 0 : areas.back().h;
    for (const ui::Rect &area : areas) {
        if (area.h > 1.5f * lowest) {
            result.extra = middle(area);
        } else {
            result.options.push_back(middle(area));
        }
    }
    return result;
}

bool is_open() { return !lv_obj_is_hidden(lv_obj_get_child(s_screen, -3)); }

void touch_option(int option) {
    const Strip strip = strip_now();
    if (option == ui::StripData::kExtra) {
        check(strip.extra.has_value(), "there is no extra option");
        if (strip.extra) touch(*strip.extra);
        return;
    }
    check(option < static_cast<int>(strip.options.size()), "there is no option " + std::to_string(option));
    if (option < static_cast<int>(strip.options.size())) touch(strip.options[option]);
}

void close_any() {
    run_with_messages(500);  // It may just have opened
    if (is_open()) touch(kClose);
    run_with_messages(500);
}

void open(const Key &wanted) {
    take_sent();
    touch(wanted.at);
    run_with_messages(500);
}
std::string sent_by_opening(const Key &wanted) {
    open(wanted);
    return take_sent();
}

void console(const char *message) {
    s_console = radio::parse_console_message(message);
    run_with_messages(100);
}

// ---- Tests

void test_each_strip_opens() {
    for (const Key &one : kKeys) {
        const std::string sent = sent_by_opening(one);
        check(sent == one.opens_with, std::string(one.name) + " opens with " + sent);
        if (std::strcmp(one.opens_with, "UIRL;") == 0) console("UIRL005;");
        if (std::strcmp(one.opens_with, "UINL;") == 0) console("UINL004;");
        check_picture(one.state, std::string("the strip of ") + one.name);
        take_sent();
        touch(kClose);
        check(take_sent() == (one.opens_with[0] != 0 ? "UIMN0;" : ""), std::string("CLOSE gives back the level of ") + one.name);
        check_picture("SSB_receive", std::string("CLOSE closes ") + one.name);
        run_with_messages(500);
    }
}

struct Case {
    const char *name;
    int option;
    const char *sent;
    bool closes;
};

void check_options(const std::vector<Case> &cases, const std::function<void()> &before) {
    for (const Case &one : cases) {
        before();
        run_with_messages(300);
        const std::string what = std::string(one.name) + " option " + std::to_string(one.option);
        open(key(one.name));
        take_sent();
        touch_option(one.option);
        const std::string sent = take_sent();
        check(sent == one.sent, what + " sends " + sent + ", not " + one.sent);
        check(is_open() != one.closes, what + (one.closes ? " stays open" : " closes"));
        close_any();
        ssb_again();
    }
}

// The questions after the first "MD;" and "DA;" come from the model: another mode has another filter
void test_every_option_in_ssb() {
    constexpr int kExtra = ui::StripData::kExtra;
    check_options(
        {
            {"MODE", 0, "MD1;MD;SH;SL;DA;", true}, {"MODE", 1, "MD2;MD;", true}, {"MODE", 2, "MD3;MD;FW;IS;VX;", true},
            {"MODE", 3, "MD7;MD;FW;IS;VX;", true}, {"MODE", 4, "MD6;MD;FW;", true}, {"MODE", 5, "MD9;MD;FW;", true},
            {"MODE", 6, "MD5;MD;SH;SL;DA;", true}, {"MODE", 7, "MD4;MD;SH;SL;DA;", true},
            {"MODE", kExtra, "DA1;DA;PR;SH;SL;", false},
            {"AGC", 0, "GC1;GC;", true}, {"AGC", 1, "GC2;GC;", true}, {"AGC", 2, "GC0;GC;", true},
            {"NR", 0, "NR0;NR;", true}, {"NR", 1, "NR1;NR;UIRL;", false}, {"NR", 2, "NR2;NR;UIRS;", false},
            {"NB", 0, "NB0;NB;", true}, {"NB", 1, "NB1;NB;UINL;", false}, {"NB", 2, "NB2;NB;UINL;", false},
            {"NB", 3, "NB3;NB;UINL;", false},
            {"NOTCH", 0, "NT00;NT;", true}, {"NOTCH", 1, "NT10;NT;", true}, {"NOTCH", 2, "NT20;NT;BP;UINF;BP;", false},
            {"NOTCH", 3, "NT21;NT;BP;UINF;BP;", false},
            {"FILTER", 0, "FL1;FL;SH;SL;", false}, {"FILTER", 1, "FL2;FL;SH;SL;", false},
            {"BAND", 0, "BU00;MD;DA;FA;", true}, {"BAND", 1, "BU01;MD;DA;FA;", true}, {"BAND", 2, "FA00005355000;FA;", true},
            {"BAND", 3, "BU02;MD;DA;FA;", true}, {"BAND", 4, "BU03;MD;DA;FA;", true}, {"BAND", 5, "", true},
            {"BAND", 6, "BU05;MD;DA;FA;", true}, {"BAND", 7, "BU06;MD;DA;FA;", true}, {"BAND", 8, "BU07;MD;DA;FA;", true},
            {"BAND", 9, "BU08;MD;DA;FA;", true}, {"BAND", 10, "BU09;MD;DA;FA;", true}, {"BAND", kExtra, "", false},
        },
        ssb_receive);
}

void in_mode(int mode) {
    ssb_receive();
    set(radio_mode_subject, mode);
    set(radio_cw_bandwidth_subject, 500);
    set(radio_cw_pitch_hz_subject, 700);
}

void test_options_of_other_modes() {
    check_options({{"FILTER", 1, "FL2;FL;FW;IS;", false}, {"NOTCH", 1, "", false}, {"NOTCH", 2, "NT20;NT;BP;UINF;BP;", false}},
                  [] { in_mode(3); });
    check_options({{"FILTER", 1, "FL2;FL;FW;", false}, {"NOTCH", 1, "NT10;NT;", true}}, [] { in_mode(6); });
    check_options({{"BAND", 2, "FA00005355000;FA;MD2;MD;SH;SL;DA;", true}}, [] { in_mode(1); });
    // Known, chosen and the level belongs to it
    const auto with_levels = [] {
        ssb_receive();
        set(radio_nr_subject, 2);
        set(radio_nb_subject, 3);
        set(radio_notch_subject, 3);
    };
    with_levels();
    run_with_messages(300);
    check(sent_by_opening(key("NR")) == "UIRS;", "NR2 has its own level");
    close_any();
    check(sent_by_opening(key("NB")) == "UINL;", "the level of NB3");
    close_any();
    check(sent_by_opening(key("NOTCH")) == "BP;UINF;", "the place of the notch");
    close_any();
    ssb_again();
}

// The server tells later which antenna it has chosen
void test_antennas_of_the_server() {
    for (int number = 1; number <= 8; number++) {
        const bool in_use = number == 1, available = number != kNotAvailable[0] && number != kNotAvailable[1];
        const std::string what = "antenna " + std::to_string(number);
        s_switch_asked = 0;
        open(key("ANTENNA"));
        touch_option(number - 1);
        check(take_sent().empty(), what + " sends something to the radio");
        check(s_switch_asked == (in_use || !available ? 0 : number), what + " asks for " + std::to_string(s_switch_asked));
        check(is_open() == !available, what + (available ? " leaves the strip open" : " closes the strip"));
        if (!available) check_picture("Choose_antenna", what + " is not available", "NOT AVAILABLE");
        close_any();
        run_with_messages(1500);
        check_picture("SSB_receive", what + " is not shown before the server tells it");
    }
    open(key("ANTENNA"));
    antenna(3);
    s_switch_asked = 0;
    touch_option(2);
    check(s_switch_asked == 0 && !is_open(), "the antenna that the server chose meanwhile is not asked for");
    ssb_again();
}

// The names of held keys leave one line for the settings, and its touch starts higher than the strip
void test_the_keys_under_a_strip_do_not_answer() {
    choose(radio_key_names_shown_subject, ui::KeyNamesShown::PressAndHold);
    ssb_again();
    const float line = ui::main_layout::line_top(ui::KeyNamesShown::PressAndHold) + ui::main_layout::kLineHeight / 2;
    const auto strip_picture = [] {
        const auto all = picture();
        return std::vector(all.begin() + ui::px(ui::main_layout::kBottomRowY) * ui::kScreenWidthPx, all.end());
    };
    for (const float x : {40.0f, ui::kWidth * 0.6f}) {  // MODE and AGC
        for (float at = 8; at < ui::kWidth; at += 16) {
            touch({x, line});
            run_with_messages(500);
            check(is_open(), "the strip does not open from the line");
            take_sent();
            const auto before = strip_picture();
            for (const float y : {360.5f, 363.0f, 365.5f}) {
                touch({at, y});
                run_with_messages(100);
            }
            check(take_sent().empty() && before == strip_picture(), "a key under the strip answers at " + std::to_string(at));
            close_any();
            run_with_messages(500);
        }
    }
    choose(radio_key_names_shown_subject, ui::KeyNamesShown::Press);
    ssb_again();
}

// The task that sends it can come too late: see antenna_link.cpp in this folder
void test_an_antenna_that_is_not_switched() {
    check(s_switching_allowed, "the antenna may not be switched in receive");
    open(key("ANTENNA"));
    touch_option(2);
    event(Kind::Tx);
    check(!s_switching_allowed, "the antenna may be switched right after the radio starts to transmit");
    event(Kind::Rx);
    run_with_messages(300);
    check(s_switching_allowed, "the antenna may not be switched after a transmission");
    event(Kind::Tuner, 1);
    check(!s_switching_allowed, "the antenna may be switched while the tuner works");
    event(Kind::Tuner, 0);
    check(s_switching_allowed, "the antenna may not be switched after the tuner has worked");
    s_arci_answers = s_message = false;
    sim_run(40'000);
    check(!s_switching_allowed, "the antenna may be switched while nobody knows whether the radio transmits");
    s_arci_answers = true;
    run_with_messages(20'000);
    check(s_switching_allowed, "the antenna may not be switched when the link is back");

    open(key("ANTENNA"));
    set(radio_updates_from_arci_subject, 0);  // ARCI does not tell a transmission now
    run_with_messages(300);
    check(!s_switching_allowed && !is_open(), "the antenna may be switched while ARCI does not tell a transmission");
    s_switch_asked = 0;
    take_sent();
    touch(key("ANTENNA").at);
    check(!is_open() && s_switch_asked == 0 && take_sent().empty(), "ANT opens while a transmission would not be told");
    s_tells_state = false;
    set(radio_updates_from_arci_subject, 1);
    run_with_messages(2500);
    check(!s_switching_allowed, "the antenna may be switched before IF; is answered");
    s_tells_state = true;
    run_with_messages(1500);
    check(s_switching_allowed, "the antenna may not be switched after the answer to IF;");
    s_power = CatPowerReport::On;
    ssb_again();
    ssb_again();
    set(radio_antenna_not_switched_subject, 1);
    check_picture("SSB_receive", "an antenna that is not switched is told, and the old one is shown", "NOT SWITCHED");
    run_with_messages(2000);
    check_picture("SSB_receive", "the message ends");
    set(radio_antenna_not_switched_subject, 2);
    check_picture("SSB_receive", "it is told again", "NOT SWITCHED");
    ssb_again();
}

void test_an_antenna_server_that_does_not_answer() {
    set(radio_antenna_select_subject, 1);
    open(key("ANTENNA"));
    s_switch_asked = 0;
    take_sent();
    s_switch_connected = false;
    touch_option(0);  // The strip still shows the antennas of the server
    check(s_switch_asked == 0 && is_open() && take_sent().empty(), "a touch on an antenna of the server does something else");
    run_with_messages(1000);
    check_picture("Choose_ANT_1_or_2", "the server is gone while the strip is open");
    s_switch_connected = true;
    touch_option(0);  // And now the two of the radio
    check(s_switch_asked == 0 && is_open() && take_sent().empty(), "a touch on ANT 1 does something else");
    run_with_messages(2000);
    check_picture("Choose_antenna", "the server is back");
    s_switch_connected = false;
    run_with_messages(2000);
    close_any();
    set(radio_antenna_select_subject, 0);
    run_with_messages(500);
    check_options({{"ANTENNA", 0, "AN199;AN;", true}, {"ANTENNA", 1, "AN299;AN;", true}}, ssb_receive);
    check(s_switch_asked == 0, "a server that is gone is asked for an antenna");
    s_switch_connected = true;
    run_with_messages(2000);
    ssb_again();
}

void test_antennas_of_the_radio() {
    s_settings.antenna_switch_enabled = false;
    run_with_messages(500);
    check_options({{"ANTENNA", 0, "AN199;AN;", true}, {"ANTENNA", 1, "AN299;AN;", true}}, ssb_receive);
    s_switch_asked = 0;
    open(key("ANTENNA"));
    touch_option(1);
    check(lv_subject_get_int(&radio_antenna_select_subject) == 1 && s_switch_asked == 0, "ANT 2 is shown at once");
    run_with_messages(500);
    open(key("ANTENNA"));
    check_picture("Choose_ANT_1_or_2", "ANT 1 and 2");
    close_any();
    s_settings.antenna_switch_enabled = true;
    ssb_again();
}

void test_vfo_b_and_memory() {
    const auto vfo = [](radio::VfoState state) {
        ssb_receive();
        state.a_hz = 14'195'000;
        state.b_hz = 14'200'000;
        state.split_known = true;
        post(radio_vfo_consolidated_subject, state);
    };
    check_options({{"BAND", 3, "BU02;MD;DA;FB;", true}, {"BAND", 2, "FB00005355000;FB;", true}},
                  [&] { vfo({.receive = radio::Vfo::B, .transmit = radio::Vfo::B}); });
    check_options({{"BAND", 3, "FR0;BU02;FR;FT;MD;DA;FA;", true}, {"BAND", 5, "FR0;FR;FT;MD;DA;FA;", true}},
                  [&] { vfo({.memory_hz = 51'810'000, .receive = radio::Vfo::Memory, .transmit = radio::Vfo::Memory, .memory_channel = 12}); });
}

void test_the_answers_win() {
    open(key("MODE"));
    touch_option(2);
    check(lv_subject_get_int(&radio_mode_subject) == 3, "CW is shown at once");
    set(radio_mode_subject, 2);  // The radio did not take it
    ssb_again();
    check_picture("SSB_receive", "the mode the radio says is shown");

    open(key("AGC"));
    touch_option(1);
    check(lv_subject_get_int(&radio_agc_subject) == 2, "FAST is shown at once");
    run_with_messages(500);
    set(radio_agc_subject, 1);
    check_picture("SSB_receive", "the AGC the radio says is shown");

    open(key("NR"));
    touch_option(2);
    console("UIRS004;");
    check(radio_model().turned_value() && radio_model().turned_value()->control == radio::Control::Nr2Speed, "the level of NR2 is open");
    set(radio_nr_subject, 1);
    console("UIRL005;");
    check_picture("Choose_NR", "the kind and the level that ARCI tells are shown");
    touch(kClose);
    ssb_again();

    // With an open strip
    open(key("BAND"));
    check_picture("Choose_band", "20 m");
    frequencies(1'840'000, 14'200'000);
    run_with_messages(100);
    take_sent();
    touch_option(5);
    check(take_sent().starts_with("BU04;"), "the console changed to 160 m, so 20 m is another band");
    ssb_again();
    open(key("MODE"));
    set(radio_data_mode_subject, 1);
    run_with_messages(500);
    take_sent();
    touch_option(ui::StripData::kExtra);
    check(take_sent().starts_with("DA0;DA;PR;"), "DATA that was set at the console goes off");
    touch(kClose);
    ssb_again();
}

void test_refused_to_open() {
    const auto on_air = [] {
        event(Kind::Tx);
        event(Kind::MainMeter, 24);
        event(Kind::Swr, 4);
        event(Kind::Alc, 15);
        run_with_messages(300);
    };
    const auto receive = [] {
        event(Kind::Rx);
        event(Kind::MainMeter, 21);
        ssb_again();
    };
    for (const Key &one : kKeys) {
        set(radio_lock_subject, 1);
        run_with_messages(100);
        check(sent_by_opening(one).empty() && !is_open(), std::string(one.name) + " opens while locked");
        set(radio_lock_subject, 0);
        run_with_messages(1600);
        on_air();
        take_sent();
        touch(one.at);
        const bool open_now = is_open();
        check(open_now == one.stays_on_air, std::string(one.name) + (open_now ? " opens on air" : " does not open on air"));
        if (!open_now) {
            check(take_sent().empty(), std::string(one.name) + " sends something on air");
            check_picture("Refused_on_air", std::string(one.name) + " on air", "ON AIR");
        }
        run_with_messages(500);
        if (open_now) touch(kClose);
        receive();
    }
    for (const int mode : {4, 5}) {
        set(radio_mode_subject, mode);
        run_with_messages(200);
        check(sent_by_opening(key("NOTCH")).empty() && !is_open(), "NOTCH opens in FM or AM");
        const bool agc = (open(key("AGC")), is_open());
        check(agc == (mode == 5), "AGC opens in FM, or not in AM");
        close_any();
        ssb_again();
    }
}

// Each reason closes each strip, and gives back its level
void test_every_reason_closes() {
    struct Reason {
        const char *name;
        std::function<void()> happens, back;
        bool only_refused_on_air = false;
        const char *sent = "UIMN0;";
    };
    const std::vector<Reason> reasons = {
        {"LOCK", [] { set(radio_lock_subject, 1); }, [] { set(radio_lock_subject, 0); }},
        {"dark", [] { screensaver_request_backlight(0); }, [] { screensaver_request_wake(); }},
        {"dimmer", [] { screensaver_set_brightness(100); }, [] { screensaver_set_brightness(200); }},
        {"transmission", [] { event(Kind::Tx); }, [] { event(Kind::Rx); event(Kind::MainMeter, 21); }, true},
        {"radio off", [] { s_power = CatPowerReport::Off; run_with_messages(1200); },
         [] {
             run_with_messages(1000);
             s_power = CatPowerReport::On;
             event(Kind::MainMeter, 21);
             run_with_messages(1200);
             event(Kind::MainMeter, 21);
         }, false, ""},
        {"link lost", [] { s_arci_answers = false; s_message = false; sim_run(40'000); },
         [] {
             s_arci_answers = true;
             event(Kind::MainMeter, 21);
             run_with_messages(3000);
             event(Kind::MainMeter, 21);
             run_with_messages(2000);
         }, false, ""},
    };
    for (const Reason &reason : reasons) {
        for (const Key &one : kKeys) {
            const std::string what = std::string(reason.name) + " with " + one.name;
            open(one);
            check(is_open(), "it opens before: " + what);
            if (std::strcmp(one.opens_with, "UIRL;") == 0) console("UIRL005;");
            if (std::strcmp(one.opens_with, "UINL;") == 0) console("UINL004;");
            const bool closes = !reason.only_refused_on_air || !one.stays_on_air;
            take_sent();
            reason.happens();
            run_with_messages(reason.sent[0] != 0 ? 200 : 0);
            check(is_open() != closes, (closes ? "does not close: " : "closes: ") + what);
            const std::string sent = take_sent();
            const bool gives_back = closes && one.opens_with[0] != 0 && reason.sent[0] != 0;
            check((sent.find("UIMN0;") != std::string::npos) == gives_back, "the level of ARCI after " + what + ": " + sent);
            reason.back();
            close_any();
            ssb_again();
            check_picture("SSB_receive", "afterwards: " + what);
        }
    }
}

// What was opened at the console belongs to the strip only when it is the level of that strip
void test_a_value_of_the_console() {
    open(key("BAND"));
    console("UIPC080;");
    take_sent();
    event(Kind::Tx);
    run_with_messages(200);
    check(!is_open() && take_sent().find("UIMN0;") == std::string::npos, "a transmission closes PWR in ARCI");
    check(radio_model().turned_value().has_value(), "PWR goes away with the strip");
    console("UIMN0;");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();

    open(key("NR"));
    console("UIRL005;");
    console("UIPC080;");  // It takes the place of the level
    take_sent();
    touch(kClose);
    check(take_sent().empty() && !is_open(), "CLOSE closes PWR in ARCI");
    console("UIMN0;");
    ssb_again();

    // A touch on a key asks for its strip, so the strip takes the place of the value
    console("UIPC080;");
    take_sent();
    touch(key("AGC").at);
    check(take_sent() == "UIMN0;" && !radio_model().turned_value(), "a strip opens over PWR");
    run_with_messages(500);
    touch(kClose);
    ssb_again();
}

// The rows, the words and the strip change in the same picture
void test_a_strip_comes_and_goes_in_one_picture() {
    const auto pictures = [] {
        int count = 0;
        for (int ms = 0; ms < 300; ms++) {
            sim_reset_stats();
            sim_run(1);
            count += sim_stats.pixels > 0;
        }
        return count;
    };
    for (const char *name : {"MODE", "AGC", "NR", "NOTCH", "FILTER", "TUNER"}) {
        run_with_messages(1000);
        const ui::Point at = key(name).at;
        sim_touch(true, px(at.x), px(at.y));
        const int opening = pictures();
        finger(false, at, 400);
        sim_touch(true, px(kClose.x), px(kClose.y));
        const int closing = pictures();
        finger(false, kClose, 400);
        check(opening == 1 && closing == 1, std::string(name) + " opens in " + std::to_string(opening) + " pictures and closes in " +
                                                std::to_string(closing));
    }
    ssb_again();
}

void test_a_choice_that_ends() {
    open(key("NOTCH"));
    set(radio_mode_subject, 4);
    run_with_messages(100);
    check(!is_open(), "FM closes the strip of the notch");
    ssb_again();
    open(key("AGC"));
    set(radio_mode_subject, 4);
    run_with_messages(100);
    check(!is_open(), "FM closes the strip of the AGC");
    ssb_again();
    open(key("MODE"));
    set(radio_mode_subject, 3);
    run_with_messages(100);
    check(is_open() && !strip_now().extra, "without DATA the strip of the mode stays");
    ssb_again();
    touch(kClose);
    run_with_messages(500);
}

void test_touch_is_ignored_after_a_change() {
    for (const Key &one : kKeys) {
        take_sent();
        touch(one.at);  // 70 ms
        const std::string opened = take_sent();
        const Strip strip = strip_now();
        for (size_t i = 0; i < 4 && i < strip.options.size(); i++) {
            finger(true, strip.options[i], 15);
            finger(false, strip.options[i], 15);
        }
        touch(kClose);
        check(take_sent().empty() && is_open(), std::string(one.name) + " takes a touch in its first 400 ms");
        run_with_messages(500);
        take_sent();
        touch(kClose);
        take_sent();
        for (int i = 0; i < 2; i++) tap(BottomKey::Rit), tap(BottomKey::Data);
        check(take_sent().empty(), std::string(one.name) + ": the row answers at once after CLOSE");
        run_with_messages(500);
    }
}

void test_what_could_not_be_sent() {
    for (const Key &one : kKeys) {
        if (std::strcmp(one.name, "TUNER") == 0) continue;    // Has its own test
        if (std::strcmp(one.name, "ANTENNA") == 0) continue;  // Not sent to the radio
        open(one);
        s_can_send = false;
        touch_option(2 % static_cast<int>(strip_now().options.size()));
        run_with_messages(100);
        s_can_send = true;
        check(is_open(), std::string(one.name) + " closes although nothing could be sent");
        touch(kClose);
        run_with_messages(2200);
        check_picture("SSB_receive", std::string(one.name) + " shows what could not be sent");
    }
    take_sent();
}

void test_one_strip_after_the_other() {
    for (const Key &first : kKeys) {
        open(first);
        for (const Key &second : kKeys) {
            const std::string_view name = second.name;
            // Options stand there
            if (name == "MODE" || name == "AGC" || name == "ANTENNA" || (name == "BAND" && &second != &kKeys[7])) continue;
            take_sent();
            touch(second.at);
            check(take_sent().empty(), std::string(second.name) + " answers behind " + first.name);
        }
        run_with_messages(500);
        check(is_open(), std::string(first.name) + " was closed by a key behind it");
        touch(kClose);
        run_with_messages(500);
    }
    ssb_again();
    open(key("NR"));
    console("UIRL005;");
    s_settings_opened = 0;
    take_sent();
    tap_gear();
    check(s_settings_opened == 0 && take_sent().empty(), "the gear answers behind a strip");
    touch(kClose);
    ssb_again();
}

// ---- A typed frequency

constexpr int kPoint = 10, kDelete = 11, kSet = 12;

void type(const char *text) {
    // The keys stand as 1 to 9 and 0 on the strip
    static const auto place = [](char c) {
        for (int i = 0; i <= kPoint; i++) {
            if (ui::typed_character(i) == c) return i;
        }
        return -1;
    };
    for (; *text != 0; text++) touch_option(place(*text));
}

void open_keys() {
    open(key("BAND"));
    touch_option(ui::StripData::kExtra);
    run_with_messages(500);
}

void test_typed_frequency() {
    open_keys();
    check(take_sent().empty(), "TYPE sends something");
    check_picture("Type_a_frequency_empty", "TYPE opens the keys");
    type("14.2");
    check_picture("Type_a_frequency", "what is typed stands on the screen");
    touch_option(kDelete);
    type("195.500");
    check_picture("Type_a_frequency_complete", "a complete frequency");
    const std::string typing = take_sent();
    check(typing.empty(), "typing sends " + typing);
    touch_option(kSet);
    check(take_sent() == "FA00014195500;FA;", "SET sends the frequency");
    check(!is_open(), "SET closes the keys");
    ssb_again();

    open_keys();
    type("60.1");
    touch_option(kSet);
    check(take_sent().empty(), "60.1 MHz is sent");
    check_picture("Type_a_frequency_too_high", "60.1", "OUT OF RANGE");
    for (int i = 0; i < 6; i++) touch_option(kDelete);
    type("7.100");
    touch_option(kSet);
    check(take_sent() == "FA00007100000;FA;", "7.100 after it");
    ssb_again();

    // What was typed before is gone
    open_keys();
    type("21");
    touch(kClose);
    run_with_messages(500);
    check_picture("SSB_receive", "CLOSE shows the frequency of the radio");
    open_keys();
    check_picture("Type_a_frequency_empty", "the keys start empty");
    event(Kind::Tx);
    run_with_messages(200);
    check(!is_open(), "a transmission closes the keys");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
}

// 144 MHz on 28 MHz, added by ARCI
void test_with_a_transverter() {
    const auto report = [](bool known) {
        post(radio_transverter_ex056_subject, transverter_ex056_data_t{.enabled = true, .power_down_mode = false, .valid = known});
        post(radio_transverter_xo_subject, transverter_xo_data_t{.offset_frequency = 116'000'000, .direction_plus = true, .valid = known});
        set(radio_transverter_enabled_subject, 1);
        run_with_messages(200);
    };
    report(false);
    open(key("BAND"));
    take_sent();
    touch_option(3);
    check(take_sent() == "UIXD;EX0560000;XO;" && is_open(), "an offset that is not known is asked first");
    post(radio_transverter_ex056_subject, transverter_ex056_data_t{.enabled = true, .power_down_mode = false, .valid = true});
    run_with_messages(200);
    s_redrawn_below = 0;
    post(radio_transverter_xo_subject, transverter_xo_data_t{.offset_frequency = 116'000'000, .direction_plus = true, .valid = true});
    run_with_messages(100);
    check(s_redrawn_below > 0, "the answer of the radio does not show which bands there are");
    report(true);
    close_any();
    open_keys();
    take_sent();
    type("144.2");
    touch_option(kSet);
    check(take_sent() == "FA00144200000;FA;", "ARCI takes the offset from what is typed");
    run_with_messages(500);
    open_keys();
    type("14.2");
    touch_option(kSet);
    check(take_sent().empty() && is_open(), "the radio cannot reach 14.2 MHz with it");
    post(radio_transverter_ex056_subject, transverter_ex056_data_t{});
    post(radio_transverter_xo_subject, transverter_xo_data_t{});
    set(radio_transverter_enabled_subject, -1);
    close_any();
    ssb_again();
}

void test_60_metres_come_back() {
    frequencies(5'357'000, 14'200'000);
    run_with_messages(100);
    frequencies(7'100'000, 14'200'000);
    run_with_messages(100);
    open(key("BAND"));
    touch_option(2);
    check(take_sent() == "FA00005357000;FA;", "60 m goes back to where it was");
    ssb_again();
}

// ---- One large meter, no growth and what it costs

void test_with_one_large_meter() {
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(200);
    for (const Key &one : kKeys) {
        if (std::strcmp(one.name, "FILTER") == 0) {
            take_sent();
            tap(ui::top_layout::half::kRightX + 40, 50);
            run_with_messages(500);
        } else {
            open(one);
        }
        if (std::strcmp(one.opens_with, "UIRL;") == 0) console("UIRL005;");
        if (std::strcmp(one.opens_with, "UINL;") == 0) console("UINL004;");
        check_picture(one.state, std::string("one large meter: ") + one.name);
        touch(kClose);
        run_with_messages(500);
        check_picture("SSB_receive", std::string("one large meter: ") + one.name + " closed");
    }
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    ssb_again();
}

int object_count() {
    static int count;
    count = 0;
    lv_obj_tree_walk(s_screen, [](lv_obj_t *, void *) { return count++, LV_OBJ_TREE_WALK_NEXT; }, nullptr);
    return count;
}

void test_nothing_grows() {
    const auto round = [] {
        for (const Key &one : kKeys) {
            open(one);
            touch(kClose);
            run_with_messages(500);
        }
        open_keys();
        type("14.1");
        close_any();
        s_knob_told = {};  // Of this test, not of the screen
    };
    round();
    ssb_again();
    const int objects = object_count(), timers = timer_count();
    const size_t before = heap_used();
    for (int i = 0; i < 50; i++) round();
    ssb_again();
    const long grown = static_cast<long>(heap_used()) - static_cast<long>(before);
    check(object_count() == objects && timer_count() == timers, "opening and closing leaves objects or timers");
    std::printf("50 rounds of all strips: %ld bytes more\n", grown);
    check(grown <= 1024, "opening and closing takes memory");
}

void test_cost() {
    // One picture, not in idle. What the strip draws itself is measured in the test of the strip
    constexpr unsigned kMost = ui::kWide ? 240'000 : 110'000;
    unsigned opening = 0, closing = 0;
    for (const Key &one : kKeys) {
        const ui::Point at = one.at;
        finger(true, at, 1);
        opening = std::max(opening, largest_picture(300));
        finger(false, at, 300);
        ssb_again();
        s_redrawn = 0;
        run_with_messages(100);
        sim_run(1000);
        check(s_redrawn == 0, std::string(one.name) + " draws while nothing happens");
        finger(true, kClose, 1);
        closing = std::max(closing, largest_picture(300));
        finger(false, kClose, 300);
        ssb_again();
    }
    std::printf("Opening draws at most %u pixels in a picture, closing %u\n", opening, closing);
    check(opening <= kMost && closing <= kMost, "opening or closing draws too much");
}

}  // namespace

int main() {
    start_receiving();
    choose(radio_antenna_touch_subject, ui::AntennaTouch::TouchKey);  // All the strips there are

    test_each_strip_opens();
    test_every_option_in_ssb();
    test_options_of_other_modes();
    test_antennas_of_the_server();
    test_an_antenna_that_is_not_switched();
    test_the_keys_under_a_strip_do_not_answer();
    test_an_antenna_server_that_does_not_answer();
    test_antennas_of_the_radio();
    test_vfo_b_and_memory();
    test_the_answers_win();
    test_refused_to_open();
    test_every_reason_closes();
    test_a_value_of_the_console();
    test_a_strip_comes_and_goes_in_one_picture();
    test_a_choice_that_ends();
    test_touch_is_ignored_after_a_change();
    test_what_could_not_be_sent();
    test_one_strip_after_the_other();
    test_typed_frequency();
    test_with_a_transverter();
    test_60_metres_come_back();
    test_with_one_large_meter();
    test_cost();
    test_nothing_grows();
    return result();
}

// The picture of the sound on the main screen, the received one and on transmit the sent one: when sound_scope is opened,
// ticked, paused and closed, and what it is told. Built as the firmware with the client of a radio unit, on a made-up sound scope.
#include "model/growth.h"
#include "model/made_up_sound_scope.h"
#include "model/main_view_filter_bench.h"
#include "radio/sound_scale.h"
#include "remote/remote_client.h"

namespace {

using sound_scope::Look;
using sound_scope::Source;
using ui::KeyNamesShown;

constexpr int kAfGain = 115;  // As ssb_receive() sets it
constexpr Look kSsb = {.low_hz = 200, .high_hz = 2800, .passband_low_hz = 200, .passband_high_hz = 2800, .af_gain = kAfGain};

// ---- The made-up client

ui::RemoteStatus s_remote = {.state = ui::RemoteState::Connected};
lv_subject_t s_remote_subject;

void tell_remote(ui::RemoteState state) {
    s_remote = {.state = state};
    lv_subject_notify(&s_remote_subject);
}

// ---- What is checked

int s_drawn_into = 0;  // Strips that LVGL sent into the area while the sound scope was drawing there
std::vector<bool> s_repainted(static_cast<size_t>(ui::kScreenWidthPx) * ui::kScreenHeightPx);  // Since the last close

void watch_the_area() {
    lv_display_add_event_cb(
        lv_display_get_default(),
        [](lv_event_t *event) {
            const auto &sent = *static_cast<const lv_area_t *>(lv_event_get_param(event));
            const sound_scope::Area &area = scope.place.area;
            const bool into = sent.x2 >= area.left && sent.x1 < area.left + area.width && sent.y2 >= area.top &&
                              sent.y1 < area.top + area.height - scope.look.covered_rows;
            if (scope.drawing && into) s_drawn_into++;
            static int closes = 0;
            if (std::exchange(closes, scope.closes) != scope.closes) std::fill(s_repainted.begin(), s_repainted.end(), false);
            for (int y = sent.y1; y <= sent.y2; y++) {
                for (int x = sent.x1; x <= sent.x2; x++) s_repainted[static_cast<size_t>(y) * ui::kScreenWidthPx + x] = true;
            }
        },
        LV_EVENT_FLUSH_START, nullptr);
}

sound_scope::Place wanted_place(KeyNamesShown names, ui::Waterfall size = ui::Waterfall::Small,
                                ui::DeckSize deck = ui::DeckSize::Slim) {
    const bool held = names == KeyNamesShown::PressAndHold, large = size == ui::Waterfall::Large;
    const float top = large ? 172 : held ? 268 : 235;
    // The large one ends above the bottom line, which the names have under them, and so does the small one unless the
    // deck is tall
    const bool line = large || deck == ui::DeckSize::Slim;
    const float bottom = !line || held ? 365 : names == KeyNamesShown::Press ? 393 : 431;
    return {.area = {.left = px(16),
                     .top = px(top),
                     .width = px(ui::kWidth - 16) - px(16),
                     .height = px(bottom) - px(top)},
            .curve_height = px(large ? 58.667f : held ? 28 : 41.333f)};
}

std::string text_of(const Look &look) {
    return std::string(look.source == Source::Sent ? "sent" : "radio") + (look.transmit ? " on air" : "") +
           (look.wave ? " with wave " : " ") + std::to_string(look.low_hz) + "-" + std::to_string(look.high_hz) +
           " passband " + std::to_string(look.passband_low_hz) + " " + std::to_string(look.passband_high_hz) + " lines " +
           std::to_string(look.line_low_hz) + " " + std::to_string(look.line_high_hz) + " pitch " +
           std::to_string(look.pitch_hz) + " covered " + std::to_string(look.covered_rows) + " gain " +
           std::to_string(look.tuning.gain_db) + " contrast " + std::to_string(look.tuning.contrast) + " averaging " +
           std::to_string(look.tuning.averaging) + (look.tuning.flatten ? " flattened" : "") + " cleaned " +
           std::to_string(look.tuning.cleaning) + " AF " +
           std::to_string(look.af_gain) + (look.mirrored ? " mirrored" : "");
}

// Every strip begins at the bottom row
int rows_under_a_strip() {
    return std::max(scope.place.area.top + scope.place.area.height - px(ui::main_layout::kBottomRowY), 0);
}

// What it is told while a strip, or the filter that the knob opens, lies over its lowest rows
Look covered(Look look = kSsb) {
    look.covered_rows = rows_under_a_strip();
    return look;
}

void check_look(const Look &wanted, const std::string &what) {
    check(scope.look == wanted, what + ": told " + text_of(scope.look) + ", not " + text_of(wanted));
}

// At the screen's rate
void check_ticking(const std::string &what) {
    constexpr int kExpected = 1000 / ui::kFrameMs;
    const int before = scope.ticks;
    run_with_messages(1000);
    const int ticks = scope.ticks - before;
    check(scope.open && ticks >= kExpected - 2 && ticks <= kExpected + 1,
          what + ": " + std::to_string(ticks) + " ticks in a second");
}

void check_still(const std::string &what) {
    const int before = scope.ticks;
    run_with_messages(1000);
    check(scope.ticks == before && !scope.drawing, what + ": " + std::to_string(scope.ticks - before) + " ticks");
}

// The sound scope drew past LVGL, so LVGL has to be told to paint there again
void check_repainted(const std::string &what) {
    int left = 0;
    const sound_scope::Area &area = scope.place.area;
    for (int y = area.top; y < area.top + area.height; y++) {
        for (int x = area.left; x < area.left + area.width; x++) {
            left += !s_repainted[static_cast<size_t>(y) * ui::kScreenWidthPx + x];
        }
    }
    check(left == 0, what + ": " + std::to_string(left) + " pixels of the last picture stay");
}

// Without a line at any moment of the next so many milliseconds
void check_no_lines_for(int ms, const std::string &what) {
    std::string seen;
    for (int done = 0; done < ms; done += 10) {
        sim_run(10);
        if (seen.empty() && (scope.look.line_low_hz >= 0 || scope.look.line_high_hz >= 0)) seen = text_of(scope.look);
    }
    check(seen.empty(), what + ": a line flashes up, told " + seen);
}

// ---- The rules of the scale

void test_scale() {
    using radio::FilterKind;
    using radio::SoundScale;
    const SoundScale all;
    check(all.low_hz == 0 && all.high_hz == 3600 && all.filter_low_hz == -1 && all.pitch_hz == -1, "all of the voice");

    radio::FilterView view = {.kind = FilterKind::Cuts, .low_hz = 200, .high_hz = 2800};
    check(radio::sound_scale(view) == SoundScale{200, 2800, 200, 2800, -1}, "just what the filter passes");
    view = {.kind = FilterKind::AmCuts, .low_hz = 0, .high_hz = 5000};
    check(radio::sound_scale(view) == SoundScale{0, 5000, 0, 5000, -1}, "not below 0 and not above 5000");
    view = {.kind = FilterKind::Cuts, .low_hz = -1, .high_hz = -1};
    check(radio::sound_scale(view) == all, "edges that are not known");
    view = {.kind = FilterKind::Cuts, .low_hz = 2800, .high_hz = 200};
    check(radio::sound_scale(view) == all, "edges the wrong way round");
    view = {.kind = FilterKind::Cuts, .low_hz = 5200, .high_hz = 6000};
    check(radio::sound_scale(view) == all, "edges above all sound");

    view = {.kind = FilterKind::Cw, .low_hz = 450, .high_hz = 950, .pitch_hz = 700};
    check(radio::sound_scale(view) == SoundScale{450, 950, 450, 950, 700}, "CW with its pitch");
    for (const int pitch : {-1, 0, 8, 299, 1201, 5000}) {
        view.pitch_hz = pitch;
        check(radio::sound_scale(view) == all, "no CW pitch: " + std::to_string(pitch));
    }
    view = {.kind = FilterKind::Cw, .low_hz = -905, .high_hz = 1095, .pitch_hz = 300};
    check(radio::sound_scale(view) == all, "the middle of the CW filter as a TS-480 tells it");
    view = {.kind = FilterKind::Cw, .low_hz = 450, .high_hz = 950, .pitch_hz = 700};
    for (const int pitch : {300, 1200}) {
        view.pitch_hz = pitch;
        check(radio::sound_scale(view).pitch_hz == pitch, "a CW pitch: " + std::to_string(pitch));
    }

    radio::RestedScale rested;
    const SoundScale first = {96, 2904}, second = {96, 2400}, third = {96, 2000};
    check(rested.at(first, 1000) == first, "the first counts at once");
    check(rested.at(second, 1100) == first && rested.at(second, 1399) == first, "a new one waits");
    check(rested.at(third, 1399) == first && rested.at(third, 1698) == first, "another one waits again");
    check(rested.at(third, 1699) == third, "after 300 ms of rest");
    check(rested.at(second, 2000) == third && rested.at(third, 2400) == third, "back before it counted");
    rested.forget();
    check(rested.at(second, 2500) == second, "at once after it was forgotten");
}

// The lines say where the edges are going while the scale on screen is still the old one
void test_filter_lines() {
    using radio::SoundScale;
    const auto check_lines = [](const SoundScale &shown, const SoundScale &wanted, int low, int high, const std::string &what) {
        const radio::FilterLines lines = radio::filter_lines(shown, wanted);
        check(lines.low_hz == low && lines.high_hz == high,
              what + ": lines " + std::to_string(lines.low_hz) + " " + std::to_string(lines.high_hz));
    };
    const SoundScale shown = {200, 2800, 200, 2800, -1, 1};
    check_lines(shown, shown, -1, -1, "nothing turned");
    check_lines(shown, {200, 2400, 200, 2400, -1, 1}, -1, 2400, "the high cut lower");
    check_lines(shown, {400, 2800, 400, 2800, -1, 1}, 400, -1, "the low cut higher");
    check_lines(shown, {400, 2400, 400, 2400, -1, 1}, 400, 2400, "both");
    check_lines(shown, {50, 3000, 50, 3000, -1, 1}, -1, -1, "outside the scale");
    check_lines(shown, {400, 2400, 400, 2400, -1, 5}, -1, -1, "another filter");
    check_lines(shown, {0, 3600}, -1, -1, "edges that are lost");
    check_lines({}, shown, -1, -1, "edges that become known");
}

// ---- The view

void go_on_air() {
    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
}

void go_off_air() {
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    run_with_messages(400);
}

// What is sent goes through the same waterfall: the scale of the receive filter stays
Look on_air(Source source, bool wave, Look look = kSsb) {
    look.source = source;
    look.transmit = true;
    look.wave = wave;
    return look;
}

void test_off_at_first() {
    run_with_messages(1000);
    check(scope.opens == 0 && scope.ticks == 0 && scope.pauses == 0, "without the setting nothing is asked");
    set(radio_tx_wave_subject, 1);
    go_on_air();
    check(scope.opens == 0 && scope.ticks == 0, "the waveform setting alone asks for a picture");
    go_off_air();
    set(radio_tx_wave_subject, 0);
    ssb_again();
}

void test_switched_on() {
    set(radio_waterfall_subject, 1);
    run_with_messages(200);
    check(scope.opens == 1 && scope.place == wanted_place(KeyNamesShown::Press), "opened for the area below the frequencies");
    check_ticking("switched on");
    check_look(kSsb, "SSB");
    check_picture("SSB_receive", "the layout with one row");
}

void test_the_field_draws_beside_it() {
    run_with_messages(1500);
    const int pauses = scope.pauses;
    const auto goes_on = [&](const std::string &what) {
        run_with_messages(200);
        check(scope.pauses == pauses, what + " stops the picture");
    };
    frequencies(14'195'010, 14'200'000);
    goes_on("a step of the tuning");
    frequencies(123'456'789, 123'000'000);
    goes_on("nine digits");
    frequencies(14'195'000, 14'200'000, true);
    goes_on("split");
    set(radio_lock_subject, 1);
    goes_on("the lock");
    set(radio_lock_subject, 0);
    frequencies(14'195'000, 14'200'000);
    goes_on("and back");
    // A strip lies over the lowest rows: the picture waits for what LVGL draws there, and goes on
    tap(BottomKey::Mode);
    run_with_messages(200);
    check_ticking("with a strip open");
    tap(kClose.x, kClose.y);
    run_with_messages(500);
    check_ticking("the strip closed");
    tap_filter();
    run_with_messages(500);
    check_ticking("with the large filter open");
    tap(kClose.x, kClose.y);
    run_with_messages(500);
    check_ticking("the large filter closed");
    ssb_again();
    check(scope.opens == 1 && scope.closes == 0, "opened once");
}

void test_transmit() {
    go_on_air();
    check_look(on_air(Source::Sent, false), "what is sent, on transmit");
    check_ticking("on transmit");
    check_picture("SSB_transmit", "on air");
    go_off_air();
    check_look(kSsb, "what is received again");
    check(scope.opens == 1 && scope.closes == 0, "the same picture through it");
}

void cw_receive() {
    kenwood_if_data_t data = {};
    data.mode = 3;
    post(radio_if_data_subject, data);
    set(radio_cw_bandwidth_subject, 500);
    set(radio_cw_pitch_hz_subject, 700);
    run_with_messages(2500);
}

void test_cw() {
    cw_receive();
    constexpr Look kCw = {.low_hz = 450, .high_hz = 950, .passband_low_hz = 450, .passband_high_hz = 950,
                          .pitch_hz = 700, .af_gain = kAfGain};
    check_look(kCw, "CW");
    go_on_air();
    check_look(on_air(Source::Radio, false, kCw), "the sidetone on transmit in CW");
    go_off_air();
    set(radio_cw_pitch_hz_subject, 2000);  // As another radio answers it
    run_with_messages(600);
    check_look({.af_gain = kAfGain}, "a CW pitch that cannot be true");
    set(radio_cw_pitch_hz_subject, 700);
    ssb_again();
    check_look(kSsb, "SSB again");
}

// AUTO flattens while DATA is on, in the modes that have it, and OFF and ON ask for nothing else
void test_flatten_follows_data() {
    ssb_again();
    const int before = lv_subject_get_int(&radio_sound_flatten_subject);
    for (const ui::SoundFlatten choice : ui::kSoundFlattens) {
        lv_subject_set_int(&radio_sound_flatten_subject, static_cast<int>(choice));
        for (const int mode : {1, 2, 3, 4, 5, 6, 7, 9, 11, 12}) {
            set(radio_mode_subject, mode);
            for (const int data : {-1, 0, 1, 0}) {
                set(radio_data_mode_subject, data);
                run_with_messages(200);
                const bool has_data = mode == 1 || mode == 2 || mode == 4 || mode == 5;
                const bool in_data = mode >= 11 || (has_data && data == 1);
                const bool wanted = choice == ui::SoundFlatten::On || (choice == ui::SoundFlatten::Auto && in_data);
                check(scope.look.tuning.flatten == wanted, "flatten " + std::to_string(static_cast<int>(choice)) + " in mode " +
                                                               std::to_string(mode) + " with DATA " + std::to_string(data));
            }
        }
    }
    lv_subject_set_int(&radio_sound_flatten_subject, before);
    ssb_again();
}

// In LSB, FSK, CW-R and LSB-DATA the picture runs the other way
void test_the_lower_sideband() {
    for (const int mode : {1, 2, 3, 4, 5, 6, 7, 9, 11, 12}) {
        set(radio_mode_subject, mode);
        run_with_messages(800);
        const bool lower = mode == 1 || mode == 6 || mode == 7 || mode == 11;
        check(scope.look.mirrored == lower, "mode " + std::to_string(mode) + ": " + text_of(scope.look));
    }
    ssb_again();
    check_look(kSsb, "USB again");
    check(scope.opens == 1 && scope.closes == 0, "the same picture through all the modes");
}

// The filter in the place of the waterfall runs the same way, and an edge follows the finger. With the waterfall off it
// is as in USB
void test_a_drag_in_the_lower_sideband() {
    for (const ui::Waterfall size : {ui::Waterfall::Small, ui::Waterfall::Off}) {
        const bool mirrored = size != ui::Waterfall::Off;
        choose(radio_waterfall_subject, size);
        set(radio_mode_subject, 1);
        run_with_messages(1500);
        open_filter();
        LargeFilterData data = large_filter_state("Filter_by_touch");
        data.listen = false;  // The key LISTEN is there, and the ruler is shorter for it
        data.mirrored = mirrored;
        const LargeFilterLayout at = LargeFilterLayout::of(data);
        float x = -1;
        for (const auto &zone : at.touch()) {
            if (zone.handle == FilterHandle::LowCut) x = (zone.left + zone.right) / 2;
        }
        // 300 Hz higher
        const float to = x + (mirrored ? -1 : 1) * 300 * (at.right - at.left) / static_cast<float>(at.ruler.to_hz - at.ruler.from_hz);
        take_sent();
        finger(true, {x, kRulerY}, 100);
        slide(x, to, 1000);
        finger(true, {to, kRulerY}, 100);
        finger(false, {to, kRulerY}, 100);
        run_with_messages(400);
        const std::string sent = take_sent();
        check(sent.find("SL06;") != std::string::npos && sent.find("SH0") == std::string::npos && sent.find("SH1") == std::string::npos,
              std::string(mirrored ? "mirrored" : "as usual") + ", the low cut pulled 300 Hz up sends " + sent);
        run_with_messages(1500);
        close_strip();
        ssb_again();
    }
    choose(radio_waterfall_subject, ui::Waterfall::Small);
    run_with_messages(500);
    check_look(kSsb, "SSB after the drags");
}

void test_scale_rests_while_the_filter_is_turned() {
    int last = 2800;
    for (const int high : {8, 7, 6}) {
        set(radio_sh_filter_subject, high);
        sim_run(200);
        const int line = scope.look.line_high_hz;
        check(line > 0 && line < last, "the line where the edge is going, not " + text_of(scope.look));
        last = line;
        Look turned = covered();
        turned.line_high_hz = line;
        check_look(turned, "while the filter is turned");
    }
    sim_run(300);
    check(scope.look.high_hz == last && scope.look.passband_high_hz == last && scope.look.line_high_hz == -1,
          "the new scale after a rest, without the line, not " + text_of(scope.look));
    set(radio_sh_filter_subject, 9);
    check_no_lines_for(200, "wider again, where the edge is outside the scale");
    check(scope.look.high_hz == last, "the old scale still, not " + text_of(scope.look));
    sim_run(200);
    check_look(covered(), "the wider scale");
    ssb_again();
    check_look(kSsb, "and back");
}

// From one filter or mode to another nothing is turned
void test_no_lines_without_turning() {
    const int filter = lv_subject_get_int(&radio_filter_subject);
    set(radio_filter_subject, filter == 2 ? 1 : 2);
    set(radio_sh_filter_subject, 6);
    check_no_lines_for(800, "filter A or B");
    check(scope.look.passband_high_hz < 2800, "the other filter's edges, not " + text_of(scope.look));
    set(radio_filter_subject, filter);
    set(radio_sh_filter_subject, 9);
    check_no_lines_for(800, "and the first one");
    cw_receive();
    ssb_again();
    check_no_lines_for(800, "back from CW");
    go_on_air();
    check_no_lines_for(400, "on air");
    go_off_air();
    check_no_lines_for(400, "off the air");
    check_look(kSsb, "SSB as before");
}

void test_another_screen() {
    lv_obj_t *const settings = lv_obj_create(nullptr);
    const int pauses = scope.pauses;
    lv_screen_load(settings);
    check(scope.pauses == pauses + 1 && !scope.drawing, "paused before the other screen is drawn");
    check_still("behind the settings");
    frequencies(14'196'000, 14'200'000);
    set(radio_vox_subject, 1);
    check_still("a change behind the settings");
    lv_screen_load(s_screen);
    run_with_messages(100);
    check_ticking("back from the settings");
    lv_obj_delete(settings);
    check(scope.opens == 1 && scope.closes == 0, "the picture stays open behind the settings");
    ssb_again();
}

void test_dark_display() {
    screensaver_request_backlight(0);
    run_with_messages(300);
    check(s_backlight == 0, "the display is dark");
    check_still("in the dark");
    frequencies(14'196'000, 14'200'000);
    check_still("a change in the dark");
    screensaver_request_wake();
    run_with_messages(300);
    check_ticking("awake again");
    check(scope.opens == 1 && scope.closes == 0, "the picture stays open in the dark");
    ssb_again();
}

void check_closed(const std::string &what) {
    run_with_messages(200);
    check(!scope.open, what + ": not closed");
    check_still(what);
    check_repainted(what);
}

void check_open_again(const std::string &what, int opens) {
    run_with_messages(200);
    check(scope.opens == opens, what + ": opened " + std::to_string(scope.opens) + " times");
    check_ticking(what);
}

void test_radio_off() {
    const int opens = scope.opens;
    s_power = CatPowerReport::Off;
    run_with_messages(1200);
    check_closed("radio off");
    check_picture("Radio_off", "the radio is off");
    run_with_messages(1500);  // "On" is ignored for 2 s after "off"
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_open_again("the radio is on again", opens + 1);
}

void test_link_lost() {
    const int opens = scope.opens;
    s_arci_answers = false;
    s_message = false;
    sim_run(40'000);
    check(radio_state() == ui::RadioState::NoLink, "the link is lost");
    check(!scope.open && !scope.drawing, "closed without a link");
    check_repainted("without a link");
    s_arci_answers = true;
    s_power = CatPowerReport::On;  // Which the start waits for, before a changed value counts as turned
    event(Kind::MainMeter, 21);
    run_with_messages(3000);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_open_again("the link is back", opens + 1);
}

void test_call_lost() {
    const int opens = scope.opens;
    tell_remote(ui::RemoteState::Error);
    check_closed("the call to the radio unit is down");
    tell_remote(ui::RemoteState::Connected);
    event(Kind::MainMeter, 21);
    run_with_messages(6000);  // Until the message is gone
    ssb_again();
    check_open_again("the call is up again", opens + 1);
}

void test_key_names() {
    int opens = scope.opens, closes = scope.closes;
    choose(radio_key_names_shown_subject, KeyNamesShown::Off);
    run_with_messages(200);
    check(scope.closes == ++closes && scope.place == wanted_place(KeyNamesShown::Off), "without names a higher area");
    check_open_again("names off", ++opens);
    check_picture("SSB_receive", "names off");

    choose(radio_key_names_shown_subject, KeyNamesShown::PressAndHold);
    run_with_messages(200);
    check(scope.closes == ++closes && scope.place == wanted_place(KeyNamesShown::PressAndHold),
          "a lower area below the words");
    check_open_again("names held", ++opens);
    check_picture("SSB_receive", "names held");

    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    run_with_messages(200);
    check(scope.closes == ++closes && scope.place == wanted_place(KeyNamesShown::Press), "the high area again");
    check_open_again("names on a press", ++opens);

    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(200);
    check(scope.opens == opens && scope.closes == closes, "the meters do not move the area");
    check_picture("SSB_receive", "one large meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    run_with_messages(200);
}

// What lies over the lowest rows of a picture, which goes on above it
void test_under_a_strip() {
    const std::string what = "names " + std::to_string(lv_subject_get_int(&radio_key_names_shown_subject));
    check(scope.look.covered_rows == 0, what + ": covered without a strip");
    tap(BottomKey::Agc);
    run_with_messages(500);
    check(large_filter_open() || scope.look.covered_rows == rows_under_a_strip(),
          what + ": told " + std::to_string(scope.look.covered_rows) + " covered rows");
    check_ticking(what + ", a strip open");
    const int pauses = scope.pauses, agc = lv_subject_get_int(&radio_agc_subject);
    set(radio_agc_subject, agc == 1 ? 2 : 1);
    run_with_messages(200);
    check(scope.pauses == pauses, what + ": a strip that draws stops the picture");
    set(radio_agc_subject, agc);
    run_with_messages(200);
    check_picture("Choose_AGC", what + ": a strip over the picture");
    tap(kClose.x, kClose.y);
    run_with_messages(500);
    check(scope.look.covered_rows == 0, what + ": covered after the strip");
    check_ticking(what + ", the strip closed");
    ssb_again();

    // The knob puts the large filter there without a strip
    turn(radio_sh_filter_subject, 9);
    run_with_messages(200);
    check(large_filter_open() && scope.look.covered_rows == rows_under_a_strip(), what + ": the filter covers nothing");
    check_ticking(what + ", the filter turned");
    run_with_messages(2500);
    ssb_again();
    check(!large_filter_open() && scope.look.covered_rows == 0, what + ": covered after the filter");
}

// Slim or tall settings below the small sound. With press + hold they are on the line with both
void test_deck_size() {
    int opens = scope.opens, closes = scope.closes;
    choose(radio_deck_size_subject, ui::DeckSize::Tall);
    run_with_messages(200);
    check(scope.closes == ++closes &&
              scope.place == wanted_place(KeyNamesShown::Press, ui::Waterfall::Small, ui::DeckSize::Tall),
          "a lower area above the tall deck");
    check_open_again("tall deck", ++opens);
    check_picture("SSB_receive", "tall deck");
    test_under_a_strip();  // Covers none of it

    choose(radio_key_names_shown_subject, KeyNamesShown::Off);
    run_with_messages(200);
    check(scope.opens == opens && scope.closes == closes, "without names the tall deck leaves the area");
    check_picture("SSB_receive", "tall deck, names off");

    choose(radio_key_names_shown_subject, KeyNamesShown::PressAndHold);
    run_with_messages(200);
    opens = scope.opens, closes = scope.closes;
    check_picture("SSB_receive", "tall deck, names held");
    choose(radio_deck_size_subject, ui::DeckSize::Slim);
    run_with_messages(200);
    check(scope.opens == opens && scope.closes == closes, "names held: the deck size moves the area");
    check_picture("SSB_receive", "slim deck, names held");

    for (const KeyNamesShown names : {KeyNamesShown::Off, KeyNamesShown::Press}) {
        choose(radio_key_names_shown_subject, names);
        run_with_messages(300);
        check(scope.place == wanted_place(names), "the higher area of the slim deck");
        test_under_a_strip();  // Over its lowest rows
    }
}

// The waveform of the sent sound takes the place of the curve: PTT and the setting only change what is told
void test_tx_wave() {
    const int opens = scope.opens, closes = scope.closes;
    set(radio_tx_wave_subject, 1);
    for (const ui::MetersAtTop meters : {ui::MetersAtTop::OneLarge, ui::MetersAtTop::Three}) {
        const std::string what = meters == ui::MetersAtTop::Three ? "three meters" : "one large meter";
        choose(radio_meters_at_top_subject, meters);
        run_with_messages(200);
        check_look(kSsb, what + ", receive");

        const int pauses = scope.pauses;
        go_on_air();
        check_look(on_air(Source::Sent, true), what + ", on air");
        go_off_air();
        check_look(kSsb, what + ", off the air");
        go_on_air();
        check(scope.pauses == pauses, what + ": PTT stops the picture");
        check_ticking(what + ", on air");
        check_picture("SSB_transmit", what + " and the waveform");
        run_with_messages(200);

        turn(radio_sh_filter_subject, 9);
        run_with_messages(200);
        check(large_filter_open(), what + ": the filter is turned on the air");
        check_look(covered(on_air(Source::Sent, true)), what + ": the waveform stays while the filter is turned");
        run_with_messages(2500);
        go_off_air();
        ssb_again();
    }

    cw_receive();
    go_on_air();
    check(scope.look.source == Source::Radio && scope.look.wave, "the sidetone in CW, not " + text_of(scope.look));
    go_off_air();
    ssb_again();

    go_on_air();
    set(radio_tx_wave_subject, 0);
    run_with_messages(200);
    check_look(on_air(Source::Sent, false), "without the setting");
    go_off_air();
    ssb_again();
    check(scope.opens == opens && scope.closes == closes, "the waveform opens the picture again");
}

// ---- The strip of the picture, opened by holding it

constexpr ui::Point kSound = {400, 300};  // In the picture, SMALL and LARGE
constexpr ui::Point kNowhere = {ui::kWidth / 2, 5};
constexpr float kRow0 = ui::main_layout::kBottomRowY + 33, kRow1 = kRow0 + 52;
constexpr ui::Point kGainDown = {56, kRow0}, kGainUp = {288, kRow0};
constexpr ui::Point kContrastDown = {56, kRow1}, kContrastUp = {288, kRow1};
constexpr ui::Point kAveragingKey = {437, kRow0}, kFlattenKey = {437, kRow1};
constexpr float kLastColumn = (546 + ui::kWidth - 126) / 2;
constexpr ui::Point kSpeedKey = {kLastColumn, kRow0}, kDefaults = {kLastColumn, kRow1};

void hold_finger(ui::Point at, uint32_t ms) {
    for (uint32_t done = 0; done < ms; done += 100) {
        s_message = true;
        finger(true, at, 100);
    }
}

void let_go(ui::Point at) {
    finger(false, at, 100);
    run_with_messages(300);
}

void press(ui::Point at) {
    touch(at);
    run_with_messages(100);
}

void open_sound_strip(const std::string &what) {
    hold_finger(kSound, 700);
    check(strip_open(), what + ": holding the picture does not open the strip");
    let_go(kSound);
    check(strip_open() && !large_filter_open(), what + ": the release after a hold is taken for a tap");
}

// Without DATA, where AUTO is as OFF
void check_tuning(const sound_scope::Tuning &wanted, const std::string &what, ui::SoundFlatten not_flat = ui::SoundFlatten::Auto) {
    const ui::SoundFlatten flatten = wanted.flatten ? ui::SoundFlatten::On : not_flat;
    Look look = kSsb;
    look.tuning = wanted;
    look.covered_rows = rows_under_a_strip();
    check_look(look, what);
    check(lv_subject_get_int(&radio_sound_gain_subject) == wanted.gain_db &&
              lv_subject_get_int(&radio_sound_contrast_subject) == wanted.contrast &&
              lv_subject_get_int(&radio_sound_averaging_subject) == wanted.averaging &&
              lv_subject_get_int(&radio_sound_flatten_subject) == static_cast<int>(flatten) &&
              lv_subject_get_int(&radio_sound_speed_subject) == static_cast<int>(wanted.speed),
          what + ": the values of the screen");
    check(s_settings.sound_gain_db == wanted.gain_db && s_settings.sound_contrast == wanted.contrast &&
              static_cast<int>(s_settings.sound_averaging) == wanted.averaging &&
              s_settings.sound_flatten == flatten &&
              static_cast<int>(s_settings.sound_speed) == static_cast<int>(wanted.speed),
          what + ": the values that are saved");
}

Change strip_shows(const sound_scope::Tuning &tuning) {
    return [tuning](MainScreenState &state) {
        state.sound.gain_db = tuning.gain_db;
        state.sound.contrast = tuning.contrast;
        state.sound.averaging = static_cast<ui::SoundAveraging>(tuning.averaging);
        state.sound.flatten = tuning.flatten ? ui::SoundFlatten::On : ui::SoundFlatten::Auto;
        state.sound.speed = static_cast<ui::SoundSpeed>(tuning.speed);
    };
}

void test_tap_and_hold(int size) {
    const std::string what = size == 2 ? "LARGE" : "SMALL";
    set(radio_waterfall_subject, size);
    ssb_again();

    press(kSound);
    run_with_messages(500);
    check(large_filter_open() == (size == 2) && strip_open() == (size == 2), what + ": a tap does what it did");
    close_strip();

    hold_finger(kSound, 300);
    check(!strip_open(), what + ": open before the hold is long enough");
    let_go(kSound);
    check(large_filter_open() == (size == 2), what + ": a short touch is a tap");
    close_strip();

    finger(true, kSound, 100);
    hold_finger(kNowhere, 700);
    let_go(kNowhere);
    check(!strip_open() && !large_filter_open(), what + ": a finger that slid off the picture");

    ssb_again();
    open_sound_strip(what);
    check_tuning({}, what + ": opened");
    check_ticking(what + ": below the strip the picture goes on");
    check_picture("Choose_waterfall", what + ": the strip");
    press(kClose);
    run_with_messages(500);
    check(!strip_open(), what + ": CLOSE");
    check_picture("SSB_receive", what + ": after CLOSE");
}

void test_the_keys_of_the_picture() {
    set(radio_waterfall_subject, 1);
    ssb_again();
    open_sound_strip("for the keys");
    const int saves = s_saves, pauses = scope.pauses;
    take_sent();

    press(kGainUp);
    check_tuning({.gain_db = 1}, "gain up once");
    press(kGainDown);
    press(kGainDown);
    check_tuning({.gain_db = -1}, "gain down twice");
    hold_finger(kGainUp, 3000);
    let_go(kGainUp);
    check_tuning({.gain_db = 12}, "gain up held to its end");
    hold_finger(kGainDown, 4000);
    let_go(kGainDown);
    check_tuning({.gain_db = -12}, "gain down held to its end");

    press(kContrastUp);
    check_tuning({.gain_db = -12, .contrast = 6}, "contrast up once");
    hold_finger(kContrastUp, 3000);
    let_go(kContrastUp);
    check_tuning({.gain_db = -12, .contrast = 10}, "contrast up to its end");
    hold_finger(kContrastDown, 3000);
    let_go(kContrastDown);
    check_tuning({.gain_db = -12, .contrast = 0}, "contrast down to its end");

    for (const int next : {1, 2, 3, 0, 1, 2}) {
        press(kAveragingKey);
        check_tuning({.gain_db = -12, .contrast = 0, .averaging = static_cast<uint8_t>(next)},
                     "averaging " + std::to_string(next));
    }
    press(kFlattenKey);
    check_tuning({.gain_db = -12, .contrast = 0, .averaging = 2, .flatten = true}, "flatten on");
    press(kSpeedKey);
    const sound_scope::Tuning changed = {.gain_db = -12, .contrast = 0, .averaging = 2, .flatten = true,
                                         .speed = sound_scope::Speed::Slow};
    check_tuning(changed, "speed slow");
    check(scope.pauses == pauses, "the keys stop the picture " + std::to_string(scope.pauses - pauses) + " times");
    check_picture("Choose_waterfall", "the strip with other values", "", strip_shows(changed));
    press(kSpeedKey);
    check_tuning({.gain_db = -12, .contrast = 0, .averaging = 2, .flatten = true, .speed = sound_scope::Speed::Long},
                 "speed long");
    press(kSpeedKey);
    const sound_scope::Tuning rapid = {.gain_db = -12, .contrast = 0, .averaging = 2, .flatten = true,
                                       .speed = sound_scope::Speed::Rapid};
    check_tuning(rapid, "speed rapid");
    check_picture("Choose_waterfall", "the strip with a rapid waterfall", "", strip_shows(rapid));
    press(kSpeedKey);
    check_tuning({.gain_db = -12, .contrast = 0, .averaging = 2, .flatten = true}, "speed fast again");
    press(kFlattenKey);
    check_tuning({.gain_db = -12, .contrast = 0, .averaging = 2}, "flatten off", ui::SoundFlatten::Off);
    press(kFlattenKey);
    check_tuning({.gain_db = -12, .contrast = 0, .averaging = 2}, "flatten auto");
    press(kFlattenKey);
    press(kSpeedKey);
    // The colors are chosen in the settings, and DEFAULTS sets them back too
    s_settings.sound_colors = ui::SoundColors::Classic;
    lv_subject_set_int(&radio_sound_colors_subject, static_cast<int>(ui::SoundColors::Classic));
    // So is the noise cleaning
    s_settings.sound_cleaning = ui::SoundCleaning::High;
    lv_subject_set_int(&radio_sound_cleaning_subject, static_cast<int>(ui::SoundCleaning::High));

    press(kDefaults);
    check_tuning({}, "DEFAULTS");
    check(s_settings.sound_colors == ui::SoundColors::Blue && lv_subject_get_int(&radio_sound_colors_subject) == 0,
          "DEFAULTS leaves the colors");
    check(s_settings.sound_cleaning == ui::SoundCleaning::Off &&
              lv_subject_get_int(&radio_sound_cleaning_subject) == 0 && scope.look.tuning.cleaning == 0,
          "DEFAULTS leaves the noise cleaning");
    check(s_saves > saves, "nothing asked to be saved");
    check(strip_open(), "a key closes the strip");
    const std::string sent = take_sent();
    check(sent.empty(), "the keys of the picture send " + sent);
    press(kClose);
    run_with_messages(500);
}

void test_the_knob_on_the_strip_of_the_picture() {
    set(radio_waterfall_subject, 1);
    ssb_again();
    const auto knob = [](radio::KnobEvent::Kind kind, int clicks = 0) {
        s_knob.push_back({kind, static_cast<int8_t>(clicks), lv_tick_get()});
        run_with_messages(200);
    };
    using Knob = radio::KnobEvent::Kind;
    s_knob_told.clear();
    open_sound_strip("for the knob");
    check(s_knob_told.starts_with("UISN2;"), "the strip takes the knob: " + s_knob_told);
    knob(Knob::Width, 2);  // To the second key
    check_tuning({}, "a turn only marks");
    check_picture("Choose_waterfall", "the knob is on a key", "", [](MainScreenState &state) { state.sound.marked = 1; });
    knob(Knob::Push);
    check_tuning({.gain_db = 1}, "a push presses");
    check(strip_open(), "a push on a key closes");
    run_with_messages(3000);
    check_tuning({.gain_db = 1}, "resting on a key presses it");
    knob(Knob::Width, -1);
    knob(Knob::Width, -1);  // Past the first to DEFAULTS
    knob(Knob::Push);
    check_tuning({}, "DEFAULTS by the knob");
    knob(Knob::Width, -1);  // To the speed
    check_tuning({}, "a turn only marks");
    check_picture("Choose_waterfall", "the knob is on the speed", "", [](MainScreenState &state) {
        state.sound.marked = static_cast<int>(ui::SoundKey::Speed);
    });
    knob(Knob::Push);
    check_tuning({.speed = sound_scope::Speed::Slow}, "a push on the speed");
    knob(Knob::Push);
    check_tuning({.speed = sound_scope::Speed::Long}, "a second push on the speed");
    knob(Knob::Push);
    check_tuning({.speed = sound_scope::Speed::Rapid}, "a third push on the speed");
    knob(Knob::Push);
    check_tuning({}, "a fourth push on the speed");
    knob(Knob::Hold);
    check(!strip_open(), "a hold of the knob does not close");

    open_sound_strip("for a push");
    knob(Knob::Push);
    check(!strip_open(), "a push without a mark does not close");
}

void test_the_strip_of_the_picture_closes() {
    set(radio_waterfall_subject, 1);
    ssb_again();
    const auto closes = [](const std::string &what, const std::function<void()> &happens,
                           const std::function<void()> &back) {
        ssb_again();
        open_sound_strip(what);
        happens();
        run_with_messages(300);
        check(!strip_open(), what + " does not close the strip");
        back();
        run_with_messages(500);
        close_strip();
    };
    closes("LOCK", [] { set(radio_lock_subject, 1); }, [] { set(radio_lock_subject, 0); });
    closes("a dark display", [] { screensaver_request_backlight(0); }, [] { screensaver_request_wake(); });
    closes("no picture", [] { set(radio_waterfall_subject, 0); }, [] { set(radio_waterfall_subject, 1); });
    closes("radio off", [] { radio_off(); }, [] { radio_on(); });

    ssb_again();
    open_sound_strip("on air");
    go_on_air();
    check(strip_open(), "a transmission closes the strip");
    go_off_air();
    press(kClose);

    set(radio_lock_subject, 1);
    run_with_messages(300);
    hold_finger(kSound, 700);
    let_go(kSound);
    check(!strip_open(), "the strip opens while locked");
    set(radio_lock_subject, 0);
    ssb_again();

    set(radio_waterfall_subject, 0);
    run_with_messages(300);
    hold_finger(kSound, 700);
    let_go(kSound);  // A tap on the large frequency, in one of the sizes
    press(kGainUp);
    check(lv_subject_get_int(&radio_sound_gain_subject) == 0, "without a picture a hold opens its strip");
    close_strip();
}

void test_strip_of_the_picture() {
    s_settings.sound_contrast = ui::kSoundContrastDefault;  // As the firmware loads it
    s_settings.sound_flatten = ui::SoundFlatten::Auto;
    for (const int size : {1, 2}) test_tap_and_hold(size);
    for (const ui::MetersAtTop meters : {ui::MetersAtTop::OneLarge, ui::MetersAtTop::Three}) {
        choose(radio_meters_at_top_subject, meters);
        run_with_messages(300);
        for (const int size : {1, 2}) test_tap_and_hold(size);
    }
    test_the_keys_of_the_picture();
    test_the_knob_on_the_strip_of_the_picture();
    test_the_strip_of_the_picture_closes();
    set(radio_waterfall_subject, 1);
    ssb_again();
}

void test_switched_off() {
    set(radio_waterfall_subject, 0);
    check_closed("switched off");
    check_picture("SSB_receive", "the large frequency again");
}

// The frequencies in the top panel: a higher picture, which a tap on it answers with the filter choice
void test_large() {
    const int opens = scope.opens, closes = scope.closes;
    set(radio_waterfall_subject, 2);
    run_with_messages(200);
    check(scope.opens == opens + 1 && scope.place == wanted_place(KeyNamesShown::Press, ui::Waterfall::Large),
          "opened for the higher area");
    ssb_again();
    check_ticking("the higher area");
    check_picture("SSB_receive", "the frequencies at the top");

    tap(400, 280);
    run_with_messages(500);
    check(large_filter_open(), "a tap on the picture does not open the filter choice");
    tap(kClose.x, kClose.y);
    run_with_messages(500);
    check(!large_filter_open(), "the filter choice stays open");

    frequencies(14'195'000, 14'202'300, true);
    run_with_messages(300);
    check_picture("Split_pile_up", "split: the second frequency in the place of FILTER");
    frequencies(14'195'000, 14'200'000);

    go_on_air();
    check_picture("SSB_transmit", "the frequencies at the top on air");
    go_off_air();
    ssb_again();

    // The meters move the frequencies, not the picture
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(300);
    check(scope.opens == opens + 1, "the meters do not move the area");
    check_picture("SSB_receive", "at the top beside one large meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    run_with_messages(300);

    choose(radio_key_names_shown_subject, KeyNamesShown::PressAndHold);
    run_with_messages(300);
    check(scope.place == wanted_place(KeyNamesShown::PressAndHold, ui::Waterfall::Large), "above the line of the held names");
    check_picture("SSB_receive", "names held, frequencies at the top");
    for (const KeyNamesShown names : {KeyNamesShown::Off, KeyNamesShown::PressAndHold, KeyNamesShown::Press}) {
        choose(radio_key_names_shown_subject, names);
        run_with_messages(300);
        check(scope.place == wanted_place(names, ui::Waterfall::Large), "the higher area with another choice of the names");
        test_under_a_strip();
    }

    set(radio_waterfall_subject, 1);
    run_with_messages(200);
    check(scope.place == wanted_place(KeyNamesShown::Press), "the lower area again");
    check_picture("SSB_receive", "one row again");
    set(radio_waterfall_subject, 0);
    check_closed("switched off from LARGE");
    check_picture("SSB_receive", "the large frequency after LARGE");
    check(scope.closes > closes, "not closed");
}

// Every change of the setting makes the parts new. Nothing of the old ones may stay
void test_nothing_grows() {
    const auto round = [] {
        for (const auto meters : {ui::MetersAtTop::OneLarge, ui::MetersAtTop::Three}) {
            choose(radio_meters_at_top_subject, meters);
            for (const int size : {2, 1, 2, 0}) {
                set(radio_waterfall_subject, size);
                run_with_messages(300);
            }
        }
    };
    round();  // The first one fills what is kept
    const size_t heap = heap_used();
    const int timers = timer_count();
    for (int i = 0; i < 20; i++) round();
    check(timer_count() == timers, "timers: " + std::to_string(timer_count()) + ", not " + std::to_string(timers));
    check(heap_used() < heap + 4096, "the heap grew by " + std::to_string(heap_used() - heap) + " bytes");
}

// The picture opens in the same update that lays out the screen. LVGL draws that first, also when its turn comes later
// than the one of the picture
void test_opens_behind_what_lvgl_draws() {
    lv_timer_t *const refresh = lv_display_get_refr_timer(lv_display_get_default());
    const int drawn_into = s_drawn_into, opens = scope.opens;
    lv_timer_set_period(refresh, 100);
    const lv_area_t corner = {0, 0, 1, 1};
    for (const int size : {1, 0, 2, 0}) {
        lv_obj_invalidate_area(lv_screen_active(), &corner);  // LVGL has just drawn, so its turn is not now
        sim_run(2);
        set(radio_waterfall_subject, size);
        run_with_messages(500);
    }
    lv_timer_set_period(refresh, LV_DEF_REFR_PERIOD);
    check(scope.opens == opens + 2, "not opened twice");
    check(s_drawn_into == drawn_into,
          "LVGL drew " + std::to_string(s_drawn_into - drawn_into) + " times into a picture that was just opened");
    s_drawn_into = drawn_into;  // Told above
}

void test_no_memory() {
    scope.has_memory = false;
    const int opens = scope.opens, pauses = scope.pauses;
    set(radio_waterfall_subject, 1);
    run_with_messages(200);
    frequencies(14'196'000, 14'200'000);
    check_still("without memory");
    check(scope.opens == opens + 1 && scope.pauses == pauses, "asked once and then left alone");
    set(radio_waterfall_subject, 0);
    run_with_messages(200);
}

}  // namespace

int main() {
    test_scale();
    test_filter_lines();
    lv_subject_init_pointer(&s_remote_subject, &s_remote);
    start_receiving();
    watch_the_area();
    test_off_at_first();
    test_switched_on();
    test_the_field_draws_beside_it();
    test_transmit();
    test_cw();
    test_the_lower_sideband();
    test_flatten_follows_data();
    test_scale_rests_while_the_filter_is_turned();
    test_no_lines_without_turning();
    test_another_screen();
    test_dark_display();
    test_a_drag_in_the_lower_sideband();  // Opens the picture anew
    test_radio_off();
    test_link_lost();
    test_call_lost();
    test_key_names();
    test_deck_size();
    test_tx_wave();
    test_strip_of_the_picture();
    test_switched_off();
    test_large();
    test_nothing_grows();
    test_opens_behind_what_lvgl_draws();
    test_no_memory();
    check(s_drawn_into == 0, "LVGL drew " + std::to_string(s_drawn_into) + " times into the picture");
    check(scope.ticks_not_open == 0, "ticked while not open");
    return result();
}

void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    lv_subject_add_observer_obj(&s_remote_subject, callback, owner, nullptr);
}
ui::RemoteStatus remote_status() { return s_remote; }
void remote_follow_arci(bool, bool) {}
void remote_listen(uint16_t, uint16_t) {}
void remote_listen_off() {}
bool cat_take_arci_started(void) { return false; }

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

constexpr Look kSsb = {.low_hz = 96, .high_hz = 2904, .filter_low_hz = 200, .filter_high_hz = 2800};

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

sound_scope::Place wanted_place(KeyNamesShown names, ui::Waterfall size = ui::Waterfall::Small) {
    const bool held = names == KeyNamesShown::PressAndHold, large = size == ui::Waterfall::Large;
    const float top = large ? 172 : held ? 268 : 235;
    // The large one ends above the bottom line, which the names have under them
    const float bottom = !large || held ? 365 : names == KeyNamesShown::Press ? 393 : 431;
    return {.area = {.left = px(16),
                     .top = px(top),
                     .width = px(ui::kWidth - 16) - px(16),
                     .height = px(bottom) - px(top)},
            .curve_height = px(large ? 58.667f : held ? 28 : 41.333f)};
}

std::string text_of(const Look &look) {
    return std::string(look.source == Source::Sent ? "sent" : "radio") + (look.transmit ? " on air" : "") +
           (look.wave ? " with wave " : " ") + std::to_string(look.low_hz) + "-" + std::to_string(look.high_hz) +
           " lines " + std::to_string(look.filter_low_hz) + " " + std::to_string(look.filter_high_hz) + " pitch " +
           std::to_string(look.pitch_hz) + " covered " + std::to_string(look.covered_rows);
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

// ---- The rules of the scale

void test_scale() {
    using radio::FilterKind;
    using radio::SoundScale;
    const SoundScale all;
    check(all.low_hz == 0 && all.high_hz == 3600 && all.filter_low_hz == -1 && all.pitch_hz == -1, "all of the voice");

    radio::FilterView view = {.kind = FilterKind::Cuts, .low_hz = 200, .high_hz = 2800};
    check(radio::sound_scale(view) == SoundScale{96, 2904, 200, 2800, -1}, "a little more than the filter passes");
    view = {.kind = FilterKind::AmCuts, .low_hz = 0, .high_hz = 5000};
    check(radio::sound_scale(view) == SoundScale{0, 5000, 0, 5000, -1}, "not below 0 and not above 5000");
    view = {.kind = FilterKind::Cuts, .low_hz = -1, .high_hz = -1};
    check(radio::sound_scale(view) == all, "edges that are not known");
    view = {.kind = FilterKind::Cuts, .low_hz = 2800, .high_hz = 200};
    check(radio::sound_scale(view) == all, "edges the wrong way round");
    view = {.kind = FilterKind::Cuts, .low_hz = 5200, .high_hz = 6000};
    check(radio::sound_scale(view) == all, "edges above all sound");

    view = {.kind = FilterKind::Cw, .low_hz = 450, .high_hz = 950, .pitch_hz = 700};
    check(radio::sound_scale(view) == SoundScale{430, 970, 450, 950, 700}, "CW with its pitch");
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
    tap(BottomKey::Mode);
    goes_on("a strip");
    check_ticking("with a strip open");
    tap(kClose.x, kClose.y);
    goes_on("the strip closed");
    run_with_messages(500);
    run_with_messages(500);
    tap_filter();
    goes_on("the large filter");
    run_with_messages(500);
    tap(kClose.x, kClose.y);
    goes_on("the large filter closed");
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
    constexpr Look kCw = {.low_hz = 430, .high_hz = 970, .filter_low_hz = 450, .filter_high_hz = 950, .pitch_hz = 700};
    check_look(kCw, "CW");
    go_on_air();
    check_look(on_air(Source::Radio, false, kCw), "the sidetone on transmit in CW");
    go_off_air();
    set(radio_cw_pitch_hz_subject, 2000);  // As another radio answers it
    run_with_messages(600);
    check_look({}, "a CW pitch that cannot be true");
    set(radio_cw_pitch_hz_subject, 700);
    ssb_again();
    check_look(kSsb, "SSB again");
}

void test_scale_rests_while_the_filter_is_turned() {
    for (const int high : {8, 7, 6}) {
        set(radio_sh_filter_subject, high);
        sim_run(200);
        check_look(kSsb, "while the filter is turned");
    }
    sim_run(300);
    check(scope.look.filter_high_hz > 0 && scope.look.filter_high_hz < 2800,
          "the new scale after a rest, not " + text_of(scope.look));
    ssb_again();
    check_look(kSsb, "and back");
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
    check(scope.opens == opens && scope.closes == closes, "without names the area is the same");
    check_ticking("names off");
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
        check_look(on_air(Source::Sent, true), what + ": the waveform stays while the filter is turned");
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

void test_switched_off() {
    set(radio_waterfall_subject, 0);
    check_closed("switched off");
    check_picture("SSB_receive", "the large frequency again");
}

// Every strip begins at the bottom row
int rows_under_a_strip() {
    return std::max(scope.place.area.top + scope.place.area.height - px(ui::main_layout::kBottomRowY), 0);
}

// What lies over the lowest rows of the large picture, which goes on above it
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
    lv_subject_init_pointer(&s_remote_subject, &s_remote);
    start_receiving();
    watch_the_area();
    test_off_at_first();
    test_switched_on();
    test_the_field_draws_beside_it();
    test_transmit();
    test_cw();
    test_scale_rests_while_the_filter_is_turned();
    test_another_screen();
    test_dark_display();
    test_radio_off();
    test_link_lost();
    test_call_lost();
    test_key_names();
    test_tx_wave();
    test_switched_off();
    test_large();
    test_nothing_grows();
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
bool cat_take_arci_started(void) { return false; }

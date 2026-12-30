// The pictures of the radio's sound on the main screen, the spectrum below the frequencies and the waveform of what is
// sent: when sound_scope is opened, ticked, paused and closed, and what it is told. Built as the firmware with the
// client of a radio unit, on a made-up sound scope.
#include "model/made_up_sound_scope.h"
#include "model/main_view_filter_bench.h"
#include "radio/sound_scale.h"
#include "remote/remote_client.h"

namespace {

using sound_scope::Area;
using sound_scope::Look;
using sound_scope::Places;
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

int s_drawn_into = 0;  // Strips that LVGL sent into a picture while the sound scope was drawing there
std::vector<bool> s_stale(static_cast<size_t>(ui::kScreenWidthPx) * ui::kScreenHeightPx);  // Not painted by LVGL since

size_t pixel(int x, int y) { return static_cast<size_t>(y) * ui::kScreenWidthPx + x; }

bool meets(const lv_area_t &sent, const Area &area) {
    return sent.x2 >= area.left && sent.x1 < area.left + area.width && sent.y2 >= area.top &&
           sent.y1 < area.top + area.height;
}

void watch_the_places() {
    scope.drew = [](const Area &area) {
        for (int y = area.top; y < area.top + area.height; y++) {
            for (int x = area.left; x < area.left + area.width; x++) s_stale[pixel(x, y)] = true;
        }
    };
    lv_display_add_event_cb(
        lv_display_get_default(),
        [](lv_event_t *event) {
            const auto &sent = *static_cast<const lv_area_t *>(lv_event_get_param(event));
            if ((scope.drawing_spectrum && meets(sent, scope.places.spectrum)) ||
                (scope.drawing_wave && meets(sent, scope.places.wave))) {
                s_drawn_into++;
            }
            for (int y = sent.y1; y <= sent.y2; y++) {
                for (int x = sent.x1; x <= sent.x2; x++) s_stale[pixel(x, y)] = false;
            }
        },
        LV_EVENT_FLUSH_START, nullptr);
}

Area spectrum_area(KeyNamesShown names) {
    const bool held = names == KeyNamesShown::PressAndHold;
    return {.left = px(16),
            .top = px(held ? 268 : 235),
            .width = px(ui::kWidth - 16) - px(16),
            .height = px(365) - px(held ? 268 : 235)};
}

// Below the title of the small filter, and as wide as its picture
Area wave_area() {
    constexpr float kX = ui::top_layout::kFilterX, kWidth = ui::top_layout::kFilterWidth;
    return {.left = px(kX), .top = px(36), .width = px(kX + kWidth) - px(kX), .height = px(120) - px(36)};
}

Places places_for(bool spectrum, bool wave, KeyNamesShown names = KeyNamesShown::Press) {
    Places places;
    if (spectrum) {
        places.spectrum = spectrum_area(names);
        places.curve_height = px(names == KeyNamesShown::PressAndHold ? 28 : 41.333f);
    }
    if (wave) places.wave = wave_area();
    return places;
}

std::string text_of(const Look &look) {
    return std::string(look.source == Source::Sent ? "sent" : "radio") + (look.transmit ? " on air" : "") +
           (look.wave ? " with wave " : " ") + std::to_string(look.low_hz) + "-" + std::to_string(look.high_hz) +
           " lines " + std::to_string(look.filter_low_hz) + " " + std::to_string(look.filter_high_hz) + " pitch " +
           std::to_string(look.pitch_hz);
}

void check_look(const Look &wanted, const std::string &what) {
    check(scope.look == wanted, what + ": told " + text_of(scope.look) + ", not " + text_of(wanted));
}

// About 30 pictures a second
void check_ticking(const std::string &what) {
    const int before = scope.ticks;
    run_with_messages(1000);
    const int ticks = scope.ticks - before;
    check(scope.open && ticks >= 28 && ticks <= 31, what + ": " + std::to_string(ticks) + " ticks in a second");
}

void check_still(const std::string &what) {
    const int before = scope.ticks;
    run_with_messages(1000);
    check(scope.ticks == before && !scope.drawing_spectrum && !scope.drawing_wave,
          what + ": " + std::to_string(scope.ticks - before) + " ticks");
}

// The sound scope drew past LVGL, so LVGL has to be told to paint there again
void check_repainted(const Area &area, const std::string &what) {
    int left = 0;
    for (int y = area.top; y < area.top + area.height; y++) {
        for (int x = area.left; x < area.left + area.width; x++) left += s_stale[pixel(x, y)];
    }
    check(area.width > 0 && left == 0, what + ": " + std::to_string(left) + " pixels of the last picture stay");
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

void test_off_at_first() {
    run_with_messages(1000);
    check(scope.opens == 0 && scope.ticks == 0 && scope.pauses == 0, "without the setting nothing is asked");
}

void test_switched_on() {
    set(radio_waterfall_subject, 1);
    run_with_messages(200);
    check(scope.opens == 1 && scope.places == places_for(true, false), "opened for the area below the frequencies");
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
    check(scope.pauses == pauses + 1 && !scope.drawing_spectrum, "paused before the other screen is drawn");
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
    check_repainted(scope.places.spectrum, what);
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
    check(!scope.open && !scope.drawing_spectrum, "closed without a link");
    check_repainted(scope.places.spectrum, "without a link");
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
    check(scope.closes == ++closes && scope.places == places_for(true, false, KeyNamesShown::PressAndHold),
          "a lower area below the words");
    check_open_again("names held", ++opens);
    check_picture("SSB_receive", "names held");

    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    run_with_messages(200);
    check(scope.closes == ++closes && scope.places == places_for(true, false), "the high area again");
    check_open_again("names on a press", ++opens);

    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(200);
    check(scope.opens == opens && scope.closes == closes, "the meters do not move the area");
    check_picture("SSB_receive", "one large meter");
    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    run_with_messages(200);
}

void test_switched_off() {
    set(radio_waterfall_subject, 0);
    check_closed("switched off");
    check_picture("SSB_receive", "the large frequency again");
}

// ---- The waveform of the sent sound, in the place of the small filter

int s_opens = 0, s_closes = 0;  // What the tests of the waveform expect

void check_opened(const Places &places, const std::string &what) {
    run_with_messages(200);
    check(scope.opens == ++s_opens && scope.places == places, what + ": not opened for these places");
    s_closes = scope.closes;
}

void check_same_opening(const std::string &what) {
    check(scope.opens == s_opens && scope.closes == s_closes, what + ": opened again");
}

// The place is LVGL's again: nothing is on its way, and the filter is painted there completely
void check_wave_gone(const std::string &what) {
    check(!scope.drawing_wave, what + ": the waveform is still being drawn");
    check_repainted(wave_area(), what);
}

void forget_the_filter_change() {
    set(radio_sh_filter_subject, 9);
    run_with_messages(2500);
}

void test_wave_with_the_waterfall() {
    set(radio_waterfall_subject, 1);
    s_opens = scope.opens;
    check_opened(places_for(true, false), "the waterfall");
    set(radio_tx_wave_subject, 1);
    check_opened(places_for(true, true), "the waterfall and the waveform");
    check_ticking("receive with both");
    check_look(kSsb, "receive with both");
    check_picture("SSB_receive", "the filter on receive");

    const int pauses = scope.pauses;
    set(radio_sh_filter_subject, 7);
    run_with_messages(200);
    check(scope.pauses == pauses, "the small filter drawn on receive stops the waterfall");
    forget_the_filter_change();

    go_on_air();
    check_look(on_air(Source::Sent, true), "the waveform on transmit");
    check(scope.drawing_wave && scope.drawing_spectrum, "both are drawn on transmit");
    check_ticking("on transmit with both");
    check_same_opening("PTT");
    check_picture("SSB_transmit", "the waveform in the place of the filter");
    run_with_messages(200);

    turn(radio_sh_filter_subject, 9);
    run_with_messages(200);
    check_look(on_air(Source::Sent, false), "the filter is turned on the air");
    check_wave_gone("the filter is turned on the air");
    check_ticking("the waterfall goes on");
    check_picture("Turn_high_cut_on_transmit", "the small filter while it is turned");
    run_with_messages(2500);
    check_look(on_air(Source::Sent, true), "the waveform is back");
    check_ticking("the waveform is back");

    int before = scope.pauses;
    lv_obj_invalidate(s_screen);
    check(scope.pauses == before + 1 && !scope.drawing_wave, "paused before LVGL draws over the waveform");
    run_with_messages(200);
    check_ticking("after a complete redraw");

    set(radio_proc_subject, 1);
    run_with_messages(400);
    check_picture("Transmit_with_PROC", "with the processor");
    set(radio_proc_subject, 0);
    run_with_messages(400);

    go_off_air();
    check_look(kSsb, "receive again");
    check_wave_gone("receive again");
    check_picture("SSB_receive", "the filter again");
    run_with_messages(200);

    before = scope.pauses;
    go_on_air();
    go_off_air();
    check(scope.pauses > before, "the waveform ends without a pause");
    check_wave_gone("a short transmission");
    check_same_opening("all of this");
}

void test_wave_in_cw() {
    cw_receive();
    go_on_air();
    check(scope.look.source == Source::Radio && scope.look.wave && scope.look.pitch_hz == 700,
          "the sidetone in CW, not " + text_of(scope.look));
    go_off_air();
    ssb_again();
}

void test_wave_alone() {
    set(radio_waterfall_subject, 0);
    check_opened(places_for(false, true), "the waveform alone");
    check_still("receive with the waveform alone");
    set(radio_sh_filter_subject, 7);
    frequencies(14'196'000, 14'200'000);
    check_still("changes on receive");
    forget_the_filter_change();
    ssb_again();
    check_picture("SSB_receive", "the usual screen on receive");

    go_on_air();
    check(scope.look.wave && scope.look.source == Source::Sent, "the waveform, not " + text_of(scope.look));
    check_ticking("on transmit");
    check_picture("SSB_transmit", "the waveform alone");
    run_with_messages(200);
    go_off_air();
    check_still("receive again");
    check_wave_gone("receive again");
    check_same_opening("PTT");
}

void test_wave_and_what_covers_it() {
    go_on_air();
    lv_obj_t *const other = lv_obj_create(nullptr);
    lv_screen_load(other);
    check(!scope.drawing_wave, "paused before the other screen is drawn");
    check_still("behind another screen");
    lv_screen_load(s_screen);
    run_with_messages(100);
    check_ticking("back from the other screen");
    lv_obj_delete(other);

    screensaver_request_backlight(0);
    run_with_messages(300);
    check_still("in the dark");
    screensaver_request_wake();
    run_with_messages(300);
    check_ticking("awake again");
    check_same_opening("another screen and the dark");

    tell_remote(ui::RemoteState::Error);
    run_with_messages(200);
    check(!scope.open, "not closed without the call");
    check_still("without the call");
    check_wave_gone("without the call");
    tell_remote(ui::RemoteState::Connected);
    event(Kind::MainMeter, 21);
    go_off_air();
    run_with_messages(6000);
    ssb_again();
    check_opened(places_for(false, true), "the call is up again");

    go_on_air();
    s_power = CatPowerReport::Off;
    run_with_messages(1200);
    check(!scope.open, "not closed with the radio off");
    check_wave_gone("the radio is off");
    check_picture("Radio_off", "the radio is off");
    run_with_messages(1500);
    s_power = CatPowerReport::On;
    event(Kind::MainMeter, 21);
    run_with_messages(1200);
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
    check_opened(places_for(false, true), "the radio is on again");
}

void test_wave_with_one_large_meter() {
    choose(radio_meters_at_top_subject, ui::MetersAtTop::OneLarge);
    run_with_messages(200);
    check(!scope.open, "one large meter has no place for the waveform");
    const int opens = scope.opens;
    go_on_air();
    check_still("on transmit with one large meter");
    check(scope.opens == opens, "opened with one large meter");
    check_picture("SSB_transmit", "one large meter on the air");
    go_off_air();
    ssb_again();

    set(radio_waterfall_subject, 1);
    s_opens = scope.opens;
    check_opened(places_for(true, false), "one large meter with the waterfall");
    go_on_air();
    check_look(on_air(Source::Sent, false), "no waveform beside a large meter");
    go_off_air();
    ssb_again();

    choose(radio_meters_at_top_subject, ui::MetersAtTop::Three);
    check_opened(places_for(true, true), "three small meters again");
    set(radio_tx_wave_subject, 0);
    check_opened(places_for(true, false), "the waveform switched off");
    go_on_air();
    check_look(on_air(Source::Sent, false), "without the setting");
    check_picture("SSB_transmit", "the filter stays without the setting");
    go_off_air();
    set(radio_waterfall_subject, 0);
    run_with_messages(200);
    check(!scope.open, "all switched off");
}

void test_no_memory() {
    scope.has_memory = false;
    const int opens = scope.opens, pauses = scope.pauses;
    set(radio_waterfall_subject, 1);
    run_with_messages(200);
    frequencies(14'196'000, 14'200'000);
    check_still("without memory");
    ssb_again();
    check(scope.opens == opens + 1 && scope.pauses == pauses, "asked once and then left alone");
    set(radio_waterfall_subject, 0);
    set(radio_tx_wave_subject, 1);
    go_on_air();
    check_picture("SSB_transmit", "the filter stays without memory", "", [](MainScreenState &s) { s.top.tx_wave = false; });
    go_off_air();
    set(radio_tx_wave_subject, 0);
    run_with_messages(200);
}

}  // namespace

int main() {
    test_scale();
    lv_subject_init_pointer(&s_remote_subject, &s_remote);
    start_receiving();
    watch_the_places();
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
    test_switched_off();
    test_wave_with_the_waterfall();
    test_wave_in_cw();
    test_wave_alone();
    test_wave_and_what_covers_it();
    test_wave_with_one_large_meter();
    test_no_memory();
    check(s_drawn_into == 0, "LVGL drew " + std::to_string(s_drawn_into) + " times into a picture");
    check(scope.ticks_not_open == 0, "ticked while not open");
    check(scope.ticks_for_nothing == 0, "ticked with nothing in sight");
    return result();
}

void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner) {
    lv_subject_add_observer_obj(&s_remote_subject, callback, owner, nullptr);
}
ui::RemoteStatus remote_status() { return s_remote; }
void remote_follow_arci(bool, bool) {}
bool cat_take_arci_started(void) { return false; }

#include "main_view_sound.h"

#include "main_screen/layout.h"
#include "main_screen/top_layout.h"
#include "main_view_parts.h"
#include "radio/radio_subjects.h"
#include "radio/touch_policy.h"
#include "remote_built.h"

// The component is only in a build with the client, so every call to it stands behind kRemoteBuilt
namespace {

constexpr uint32_t kTickMs = 33;

sound_scope::Area in_pixels(const ui::Rect &rect) {
    const lv_area_t area = ui::to_px(rect);
    return {.left = static_cast<int>(area.x1),
            .top = static_cast<int>(area.y1),
            .width = static_cast<int>(lv_area_get_width(&area)),
            .height = static_cast<int>(lv_area_get_height(&area))};
}

sound_scope::Places spectrum_place() {
    const ui::main_layout::SoundArea sound = ui::main_layout::sound_area(key_names_shown());
    return {.spectrum = in_pixels(sound.area), .curve_height = ui::px(sound.curve_height), .wave = {}};
}

// The places the settings ask for. The waveform needs the three small meters, which leave the filter in view
sound_scope::Places wanted_places() {
    const ui::RadioState radio = radio_state();
    sound_scope::Places places;
    if (radio != ui::RadioState::Receive && radio != ui::RadioState::Transmit) return places;
    if (sound_below()) places = spectrum_place();
    const bool three = lv_subject_get_int(&radio_meters_at_top_subject) == static_cast<int>(ui::MetersAtTop::Three);
    if (three && lv_subject_get_int(&radio_tx_wave_subject) > 0) places.wave = in_pixels(ui::top_layout::kWaveArea);
    return places;
}

lv_area_t pixels_of(const sound_scope::Area &area) {
    return {area.left, area.top, area.left + area.width - 1, area.top + area.height - 1};
}

bool meets(const lv_area_t &changed, const sound_scope::Area &area) {
    const lv_area_t other = pixels_of(area);
    return changed.x1 <= other.x2 && changed.x2 >= other.x1 && changed.y1 <= other.y2 && changed.y2 >= other.y1;
}

}  // namespace

void MainViewSound::create(lv_obj_t *screen) {
    screen_ = screen;
    timer_ = lv_timer_create(
        [](lv_timer_t *timer) { static_cast<MainViewSound *>(lv_timer_get_user_data(timer))->tick(); }, kTickMs, this);
    lv_timer_pause(timer_);

    // Whatever LVGL is about to draw there, another screen or the screensaver as much as the main screen itself. It is
    // noted also for a picture that is not in sight yet
    lv_display_t *display = lv_obj_get_display(screen);
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            auto &sound = *static_cast<MainViewSound *>(lv_event_get_user_data(event));
            const lv_area_t &changed = *static_cast<const lv_area_t *>(lv_event_get_param(event));
            if (meets(changed, spectrum_place().spectrum)) sound.drawing_spectrum_ = true;
            if (meets(changed, in_pixels(ui::top_layout::kWaveArea))) sound.drawing_wave_ = true;
            sound.follow();
        },
        LV_EVENT_INVALIDATE_AREA, this);
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            auto &sound = *static_cast<MainViewSound *>(lv_event_get_user_data(event));
            sound.drawing_spectrum_ = sound.drawing_wave_ = false;
            sound.follow();
        },
        LV_EVENT_REFR_READY, this);
    lv_subject_add_observer_obj(
        &radio_backlight_subject,
        [](lv_observer_t *observer, lv_subject_t *) { static_cast<MainViewSound *>(lv_observer_get_user_data(observer))->follow(); },
        screen, this);
}

void MainViewSound::update(const radio::FilterReadings &filter, bool large_filter) {
    const sound_scope::Places places = wanted_places();
    transmit_ = radio_state() == ui::RadioState::Transmit;
    // The small filter comes back while the large one is open, which it also is while the filter is turned
    const bool wave = places.wave.width > 0 && transmit_ && !large_filter;
    if (wave_ && (!wave || places != places_)) end_wave();
    if (asked_ && places != places_) close();

    // What is sent is the microphone, but in CW it is the sidetone, which the sound of the radio holds
    const bool cw = radio::is_cw(lv_subject_get_int(&radio_mode_subject));
    source_ = transmit_ && !cw ? sound_scope::Source::Sent : sound_scope::Source::Radio;
    scale_ = radio::sound_scale(radio::filter_view(filter));

    if (!asked_ && places != sound_scope::Places{}) {
        asked_ = true;
        places_ = places;
        rested_.forget();
        if constexpr (kRemoteBuilt) open_ = sound_scope::open(places);
    }
    wave_ = wave && open_;
    follow();
}

bool MainViewSound::may_tick() const {
    const bool spectrum = places_.spectrum.width > 0;
    if (!open_ || (!spectrum && !wave_)) return false;  // Nothing in sight
    if ((spectrum && drawing_spectrum_) || (wave_ && drawing_wave_)) return false;
    return lv_screen_active() == screen_ && lv_subject_get_int(&radio_backlight_subject) > 0;
}

void MainViewSound::follow() {
    if (may_tick() == ticking_) return;
    if (ticking_) {
        stop();
        return;
    }
    ticking_ = true;
    lv_timer_resume(timer_);
}

// Returns when nothing is on its way to the screen any more
void MainViewSound::stop() {
    ticking_ = false;
    lv_timer_pause(timer_);
    if constexpr (kRemoteBuilt) sound_scope::pause();
}

void MainViewSound::tick() {
    if (!may_tick()) {  // Another screen that LVGL has not drawn yet
        follow();
        return;
    }
    const radio::SoundScale &scale = rested_.at(scale_, lv_tick_get());
    const sound_scope::Look look = {.source = source_,
                                    .transmit = transmit_,
                                    .wave = wave_,
                                    .low_hz = scale.low_hz,
                                    .high_hz = scale.high_hz,
                                    .filter_low_hz = scale.filter_low_hz,
                                    .filter_high_hz = scale.filter_high_hz,
                                    .pitch_hz = scale.pitch_hz};
    if constexpr (kRemoteBuilt) sound_scope::tick(look);
}

// LVGL draws there again, the whole place, and nothing of the waveform may arrive after that
void MainViewSound::end_wave() {
    wave_ = false;
    stop();
    repaint(places_.wave);
}

void MainViewSound::close() {
    const bool was_open = open_;
    asked_ = open_ = false;
    follow();
    if (!was_open) return;
    if constexpr (kRemoteBuilt) sound_scope::close();
    // Else the last picture would stay, for one where the link is lost
    repaint(places_.spectrum);
}

void MainViewSound::repaint(const sound_scope::Area &area) {
    if (area.width <= 0) return;
    const lv_area_t pixels = pixels_of(area);
    lv_obj_invalidate_area(screen_, &pixels);
}

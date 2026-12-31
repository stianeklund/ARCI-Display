#include "main_view_sound.h"

#include <algorithm>
#include <utility>

#include "main_screen/layout.h"
#include "main_view_filter.h"
#include "main_view_parts.h"
#include "radio/radio_subjects.h"
#include "radio/touch_policy.h"
#include "remote_built.h"

// The component is only in a build with the client, so every call to it stands behind kRemoteBuilt
namespace {

static_assert(sound_scope::Tuning{}.contrast == ui::kSoundContrastDefault);

// AUTO follows DATA, which can change without a new scale
bool flattened() {
    const auto choice = static_cast<ui::SoundFlatten>(lv_subject_get_int(&radio_sound_flatten_subject));
    if (choice != ui::SoundFlatten::Auto) return choice == ui::SoundFlatten::On;
    return radio::in_data_mode(lv_subject_get_int(&radio_mode_subject), lv_subject_get_int(&radio_data_mode_subject) > 0);
}

sound_scope::Tuning tuning() {
    return {.gain_db = static_cast<int8_t>(lv_subject_get_int(&radio_sound_gain_subject)),
            .contrast = static_cast<uint8_t>(lv_subject_get_int(&radio_sound_contrast_subject)),
            .averaging = static_cast<uint8_t>(lv_subject_get_int(&radio_sound_averaging_subject)),
            .flatten = flattened(),
            .speed = static_cast<sound_scope::Speed>(lv_subject_get_int(&radio_sound_speed_subject)),
            .colors = static_cast<sound_scope::Colors>(lv_subject_get_int(&radio_sound_colors_subject)),
            .cleaning = static_cast<uint8_t>(lv_subject_get_int(&radio_sound_cleaning_subject))};
}

sound_scope::Place place_in_pixels() {
    const ui::main_layout::SoundArea sound =
        ui::main_layout::sound_area(key_names_shown(), waterfall_shown(), deck_size());
    const lv_area_t area = ui::to_px(sound.area);
    return {.area = {.left = static_cast<int>(area.x1),
                     .top = static_cast<int>(area.y1),
                     .width = static_cast<int>(lv_area_get_width(&area)),
                     .height = static_cast<int>(lv_area_get_height(&area))},
            .curve_height = ui::px(sound.curve_height)};
}

lv_area_t pixels_of(const sound_scope::Area &area) {
    return {area.left, area.top, area.left + area.width - 1, area.top + area.height - 1};
}

}  // namespace

void MainViewSound::create(lv_obj_t *screen) {
    screen_ = screen;
    timer_ = lv_timer_create(
        [](lv_timer_t *timer) { static_cast<MainViewSound *>(lv_timer_get_user_data(timer))->tick(); },
        ui::kFrameMs, this);
    lv_timer_pause(timer_);

    // Whatever LVGL is about to draw there, another screen or the screensaver as much as the field itself
    lv_display_t *display = lv_obj_get_display(screen);
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            auto &sound = *static_cast<MainViewSound *>(lv_event_get_user_data(event));
            if (sound.drawing_) return;
            const lv_area_t *changed = static_cast<const lv_area_t *>(lv_event_get_param(event));
            lv_area_t area = pixels_of(place_in_pixels().area);
            area.y2 -= sound.covered_rows_;
            if (changed->x1 > area.x2 || changed->x2 < area.x1 || changed->y1 > area.y2 || changed->y2 < area.y1) return;
            sound.drawing_ = true;
            sound.follow();
        },
        LV_EVENT_INVALIDATE_AREA, this);
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            auto &sound = *static_cast<MainViewSound *>(lv_event_get_user_data(event));
            sound.drawing_ = false;
            sound.follow();
        },
        LV_EVENT_REFR_READY, this);
    lv_subject_add_observer_obj(
        &radio_backlight_subject,
        [](lv_observer_t *observer, lv_subject_t *) { static_cast<MainViewSound *>(lv_observer_get_user_data(observer))->follow(); },
        screen, this);
}

void MainViewSound::update(const radio::FilterReadings &filter, bool covered_below) {
    const ui::RadioState radio = radio_state();
    const bool on_air = radio == ui::RadioState::Receive || radio == ui::RadioState::Transmit;
    const bool wanted = on_air && waterfall_shown() != ui::Waterfall::Off;
    const sound_scope::Place place = place_in_pixels();
    if (asked_ && (!wanted || place != place_)) close();

    // What is sent is the microphone, but in CW it is the sidetone, which the sound of the radio holds
    const bool cw = radio::is_cw(lv_subject_get_int(&radio_mode_subject));
    transmit_ = radio == ui::RadioState::Transmit;
    source_ = transmit_ && !cw ? sound_scope::Source::Sent : sound_scope::Source::Radio;
    scale_ = radio::sound_scale(radio::filter_view(filter));
    scale_.filter = radio::filter_in_use(filter);
    scale_.mirrored = radio::lower_sideband(filter.cat_mode);

    if (wanted && !asked_) {
        asked_ = true;
        place_ = place;
        rested_.forget();
        if constexpr (kRemoteBuilt) open_ = sound_scope::open(place);
    }
    // Every strip begins where the bottom row does
    const int below = place.area.top + place.area.height - ui::px(ui::main_layout::kBottomRowY);
    cover(covered_below ? std::max(below, 0) : 0);
    follow();
}

void MainViewSound::cover(int rows) {
    const int before = std::exchange(covered_rows_, rows);
    if constexpr (kRemoteBuilt) {
        // No copy under way may land on what LVGL draws there. Those of later ticks leave these rows out
        if (rows > before) sound_scope::pause();
    }
    if (rows >= before) return;
    // LVGL draws what was covered anew, and the picture waits for that
    lv_area_t free = pixels_of(place_in_pixels().area);
    free.y1 = free.y2 - before + 1;
    free.y2 -= rows;
    lv_obj_invalidate_area(screen_, &free);
}

bool MainViewSound::covered() const {
    return drawing_ || lv_screen_active() != screen_ || lv_subject_get_int(&radio_backlight_subject) <= 0;
}

void MainViewSound::follow() {
    const bool wanted = open_ && !covered();
    if (wanted == ticking_) return;
    ticking_ = wanted;
    if (wanted) {
        lv_timer_resume(timer_);
        return;
    }
    lv_timer_pause(timer_);
    if constexpr (kRemoteBuilt) sound_scope::pause();
}

void MainViewSound::tick() {
    if (covered()) {  // Another screen that LVGL has not drawn yet
        follow();
        return;
    }
    const radio::SoundScale &scale = rested_.at(scale_, lv_tick_get());
    const radio::FilterLines lines = radio::filter_lines(scale, scale_);
    // The settings are read here, because they change while the main screen is not shown
    const bool wave = transmit_ && lv_subject_get_int(&radio_tx_wave_subject) > 0;
    // Not from update(): the edges follow the knob between two changes of the screen too
    // With WIDE for both nothing is heard through it, so nothing is gray
    const auto filtered = [](lv_subject_t &where) {
        return lv_subject_get_int(&where) == static_cast<int>(ui::ListenSound::Filtered);
    };
    const bool used = filtered(radio_listen_speaker_subject) || filtered(radio_listen_usb_subject);
    const std::optional<radio::ListeningEdges> heard = used ? listening_edges() : std::nullopt;
    const sound_scope::Look look = {.source = source_,
                                    .transmit = transmit_,
                                    .wave = wave,
                                    .low_hz = scale.low_hz,
                                    .high_hz = scale.high_hz,
                                    .mirrored = scale.mirrored,
                                    .passband_low_hz = scale.filter_low_hz,
                                    .passband_high_hz = scale.filter_high_hz,
                                    .line_low_hz = lines.low_hz,
                                    .line_high_hz = lines.high_hz,
                                    .pitch_hz = scale.pitch_hz,
                                    .heard_low_hz = heard ? heard->low_hz : -1,
                                    .heard_high_hz = heard ? heard->high_hz : -1,
                                    .covered_rows = covered_rows_,
                                    .tuning = tuning(),
                                    .af_gain = lv_subject_get_int(&radio_af_gain_subject)};
    if constexpr (kRemoteBuilt) sound_scope::tick(look);
}

void MainViewSound::close() {
    const bool was_open = open_;
    asked_ = open_ = false;
    follow();
    if (!was_open) return;
    if constexpr (kRemoteBuilt) sound_scope::close();
    // Else the last picture would stay, for one where the link is lost
    const lv_area_t area = pixels_of(place_.area);
    lv_obj_invalidate_area(screen_, &area);
}

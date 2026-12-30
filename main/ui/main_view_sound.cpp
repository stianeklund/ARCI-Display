#include "main_view_sound.h"

#include "main_screen/layout.h"
#include "main_view_parts.h"
#include "radio/radio_subjects.h"
#include "radio/touch_policy.h"
#include "remote_built.h"

// The component is only in a build with the client, so every call to it stands behind kRemoteBuilt
namespace {

constexpr uint32_t kTickMs = 33;

sound_scope::Area area_in_pixels() {
    const ui::main_layout::SoundArea sound = ui::main_layout::sound_area(key_names_shown());
    const lv_area_t area = ui::to_px(sound.area);
    return {.left = static_cast<int>(area.x1),
            .top = static_cast<int>(area.y1),
            .width = static_cast<int>(lv_area_get_width(&area)),
            .height = static_cast<int>(lv_area_get_height(&area)),
            .curve_height = ui::px(sound.curve_height)};
}

lv_area_t pixels_of(const sound_scope::Area &area) {
    return {area.left, area.top, area.left + area.width - 1, area.top + area.height - 1};
}

}  // namespace

void MainViewSound::create(lv_obj_t *screen) {
    screen_ = screen;
    timer_ = lv_timer_create(
        [](lv_timer_t *timer) { static_cast<MainViewSound *>(lv_timer_get_user_data(timer))->tick(); }, kTickMs, this);
    lv_timer_pause(timer_);

    // Whatever LVGL is about to draw there, another screen or the screensaver as much as the field itself
    lv_display_t *display = lv_obj_get_display(screen);
    lv_display_add_event_cb(
        display,
        [](lv_event_t *event) {
            auto &sound = *static_cast<MainViewSound *>(lv_event_get_user_data(event));
            const lv_area_t *changed = static_cast<const lv_area_t *>(lv_event_get_param(event));
            const lv_area_t area = pixels_of(area_in_pixels());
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

void MainViewSound::update(const radio::FilterReadings &filter) {
    const ui::RadioState radio = radio_state();
    const bool wanted = sound_below() && (radio == ui::RadioState::Receive || radio == ui::RadioState::Transmit);
    const sound_scope::Area area = area_in_pixels();
    if (asked_ && (!wanted || area != area_)) close();

    const bool cw = radio::is_cw(lv_subject_get_int(&radio_mode_subject));
    show_ = radio != ui::RadioState::Transmit ? sound_scope::Show::Spectrum
            : cw ? sound_scope::Show::RadioWave  // Which holds the sidetone
                 : sound_scope::Show::MicrophoneWave;
    scale_ = radio::sound_scale(radio::filter_view(filter));

    if (wanted && !asked_) {
        asked_ = true;
        area_ = area;
        rested_.forget();
        if constexpr (kRemoteBuilt) open_ = sound_scope::open(area);
    }
    follow();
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
    const sound_scope::Look look = {.show = show_,
                                    .low_hz = scale.low_hz,
                                    .high_hz = scale.high_hz,
                                    .filter_low_hz = scale.filter_low_hz,
                                    .filter_high_hz = scale.filter_high_hz,
                                    .pitch_hz = scale.pitch_hz};
    if constexpr (kRemoteBuilt) sound_scope::tick(look);
}

void MainViewSound::close() {
    const bool was_open = open_;
    asked_ = open_ = false;
    follow();
    if (!was_open) return;
    if constexpr (kRemoteBuilt) sound_scope::close();
    // Else the last picture would stay, for one where the link is lost
    const lv_area_t area = pixels_of(area_);
    lv_obj_invalidate_area(screen_, &area);
}

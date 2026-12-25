#include "main_view.h"

#include <ctime>
#include <optional>

#include "esp_log.h"
#include "macro_library.h"
#include "main_view_parts.h"
#include "main_view_values.h"
#include "radio/radio_subjects.h"
#include "radio_model.h"
#include "uart.h"
#include "ui.h"

namespace {
constexpr char kTag[] = "MAIN_VIEW";
constexpr uint32_t kFrameMs = 33;
constexpr uint32_t kClockMs = 200;          // The clock of the chip changes at any moment within a tick
constexpr uint32_t kSplitAnswerMs = 1000;  // The radio answers within a tenth of this

using Parts = uint8_t;
constexpr Parts kTop = 1, kField = 2, kFunctions = 4, kBottom = 8, kKeyNames = 16, kStrip = 32;
constexpr Parts kAllParts = kTop | kField | kFunctions | kBottom | kKeyNames | kStrip;
constexpr Parts kBehindStrip = kBottom | kKeyNames;
constexpr Parts kFirst = kTop | kField;

// Which parts of the screen show a value
struct Source {
    lv_subject_t *subject;
    Parts parts;
};
constexpr Source kSources[] = {
    {&radio_mode_subject, kTop | kFunctions | kBottom},
    {&radio_data_mode_subject, kTop | kFunctions | kBottom},
    {&radio_vox_subject, kFunctions},
    {&radio_proc_subject, kTop | kFunctions},
    {&radio_preamp_subject, kFunctions},
    {&radio_att_subject, kFunctions},
    {&radio_nr_subject, kFunctions},
    {&radio_nb_subject, kFunctions},
    {&radio_at_status_subject, kFunctions | kStrip},
    {&radio_transverter_ex056_subject, kFunctions},
    {&radio_transverter_enabled_subject, kFunctions},
    {&radio_notch_subject, kTop | kFunctions},
    {&radio_notch_freq_subject, kTop},
    {&radio_filter_subject, kTop},
    {&radio_sh_filter_subject, kTop},
    {&radio_sl_filter_subject, kTop},
    {&radio_ssb_filter_mode_subject, kTop},
    {&radio_ssb_data_filter_mode_subject, kTop},
    {&radio_cw_bandwidth_subject, kTop},
    {&radio_cw_shift_hz_subject, kTop},
    {&radio_cw_pitch_hz_subject, kTop},
    {&radio_solid_filter_graph_subject, kTop},
    {&radio_meters_at_top_subject, kTop},
    {&radio_af_gain_subject, kTop},
    {&radio_rf_gain_subject, kTop},
    {&radio_lock_subject, kField},
    {&radio_fine_step_subject, kField},
    {&radio_vfo_consolidated_subject, kField | kBottom},
    {&radio_if_data_subject, kField | kBottom},
    {&radio_rit_status_subject, kField | kBottom},
    {&radio_xit_status_subject, kField | kBottom},
    {&radio_agc_subject, kBottom},
    {&radio_antenna_select_subject, kBottom},
    {&radio_antenna_state_subject, kBottom},
    {&radio_antenna_names_subject, kBottom},
};

radio::Touch touch_of(ui::FunctionKey key) {
    using ui::FunctionKey;
    using radio::Touch;
    switch (key) {
        case FunctionKey::Vox: return Touch::Vox;
        case FunctionKey::Xvtr: return Touch::Xvtr;
        case FunctionKey::Tuner: return Touch::Tuner;
        case FunctionKey::Proc: return Touch::Processor;
        case FunctionKey::Preamp: return Touch::Preamp;
        case FunctionKey::Attenuator: return Touch::Attenuator;
        case FunctionKey::Notch: return Touch::Notch;
        case FunctionKey::NoiseReduction: return Touch::NoiseReduction;
        case FunctionKey::NoiseBlanker: break;
    }
    return Touch::NoiseBlanker;
}

radio::Touch touch_of(ui::BottomKey key) {
    using ui::BottomKey;
    using radio::Touch;
    switch (key) {
        case BottomKey::Mode: return Touch::Mode;
        case BottomKey::Data: return Touch::Data;
        case BottomKey::Band: return Touch::Band;
        case BottomKey::Agc: return Touch::Agc;
        case BottomKey::Split: return Touch::Split;
        case BottomKey::Rit: return Touch::Rit;
        case BottomKey::Antenna: return Touch::Antenna;
        case BottomKey::Xit: break;
    }
    return Touch::Xit;
}

class MainView {
public:
    lv_obj_t *create();

private:
    void observe(lv_obj_t *screen);
    template <Parts parts>
    void observe(RadioModel::Part part, lv_obj_t *screen);
    ui::MainScreen::Actions actions();

    // Many values can change at once. The parts are filled one time for all of them, at most once in a frame
    void changed(Parts parts);
    void update();
    void on_clock_tick();

    void on_touch(radio::Touch touch);
    void on_option(int option);
    void set_choice(std::optional<radio::Touch> key);
    void close_choice();
    void check_choice();
    std::optional<bool> split() const {
        if (touched_split_ || !radio_model().vfo().split_known) return touched_split_;
        return radio_model().vfo().split;
    }
    void end_touched_split();

    ui::MainScreen screen_;
    lv_timer_t *frame_timer_ = nullptr;  // Paused while nothing changed
    Parts changed_ = 0;
    bool rest_waits_ = false;  // The first half of a large change is on the screen

    time_t shown_time_ = 0;
    AntennaSwitch shown_switch_;

    std::optional<radio::Touch> choice_;  // The key whose strip is open
    bool choice_while_tuning_ = false;    // TUNE stops the tuner then

    // The split as it was touched. The parser does not repeat an equal state, so a radio that refuses is only
    // seen by the time that went by
    std::optional<bool> touched_split_;
    uint32_t split_touched_at_ = 0;
};

MainView &main_view() {
    static MainView view;
    return view;
}

lv_obj_t *MainView::create() {
    lv_obj_t *screen = screen_.create(actions());
    frame_timer_ = lv_timer_create(
        [](lv_timer_t *timer) { static_cast<MainView *>(lv_timer_get_user_data(timer))->update(); }, kFrameMs, this);
    lv_timer_create([](lv_timer_t *timer) { static_cast<MainView *>(lv_timer_get_user_data(timer))->on_clock_tick(); },
                    kClockMs, this);
    observe(screen);
    changed(kAllParts);
    return screen;
}

template <Parts parts>
void MainView::observe(RadioModel::Part part, lv_obj_t *screen) {
    radio_model().observe(part, [](lv_observer_t *, lv_subject_t *) { main_view().changed(parts); }, screen);
}

void MainView::observe(lv_obj_t *screen) {
    using Part = RadioModel::Part;
    // First, because it changes others in this list
    lv_subject_add_observer_obj(
        &radio_if_data_subject, [](lv_observer_t *, lv_subject_t *) { take_values_of_if(); }, screen, nullptr);
    for (const Source &source : kSources) {
        lv_subject_add_observer_obj(
            source.subject,
            [](lv_observer_t *observer, lv_subject_t *) {
                main_view().changed(static_cast<const Source *>(lv_observer_get_user_data(observer))->parts);
            },
            screen, const_cast<Source *>(&source));
    }
    lv_subject_add_observer_obj(
        macro_library_changed_subject(), [](lv_observer_t *, lv_subject_t *) { main_view().changed(kKeyNames); }, screen,
        nullptr);
    // The next touch could be meant to wake the display, so TUNE must not wait for it
    lv_subject_add_observer_obj(
        &radio_backlight_subject, [](lv_observer_t *, lv_subject_t *) { main_view().close_choice(); }, screen, nullptr);
    observe<kTop>(Part::Meters, screen);
    observe<kTop>(Part::TurnedValue, screen);
    observe<kField | kBottom>(Part::Vfo, screen);
    observe<kAllParts & ~kStrip>(Part::Transmit, screen);
    observe<kAllParts>(Part::Link, screen);
}

ui::MainScreen::Actions MainView::actions() {
    using radio::Touch;
    return {
        .function_key = {[](void *view, ui::FunctionKey key) { static_cast<MainView *>(view)->on_touch(touch_of(key)); }, this},
        .bottom_key = {[](void *view, ui::BottomKey key) { static_cast<MainView *>(view)->on_touch(touch_of(key)); }, this},
        .open_filter = {[](void *view) { static_cast<MainView *>(view)->on_touch(Touch::Filter); }, this},
        .open_settings = {[](void *view) {
                              static_cast<MainView *>(view)->close_choice();
                              ui_show_settings();
                          }, this},
        .open_bands = {[](void *view) { static_cast<MainView *>(view)->on_touch(Touch::Frequency); }, this},
        .choose = {[](void *view, int option) { static_cast<MainView *>(view)->on_option(option); }, this},
        .close_strip = {[](void *view) { static_cast<MainView *>(view)->close_choice(); }, this},
    };
}

void MainView::changed(Parts parts) {
    changed_ |= parts;
    lv_timer_resume(frame_timer_);
}

void MainView::update() {
    end_touched_split();
    check_choice();
    const bool strip_open = choice_.has_value();
    const Parts later = strip_open ? kBehindStrip : 0;  // Until it closes: nobody sees them
    Parts parts = changed_ & ~later;
    // A transmission changes nearly all: too much for one picture, so its rows follow in the next one.
    // With a strip that opens or closes all belongs together
    rest_waits_ = !rest_waits_ && (parts & kField) && (parts & kFunctions) && !(parts & kStrip);
    if (rest_waits_) parts &= kFirst;
    changed_ &= ~parts;
    if (!rest_waits_) lv_timer_pause(frame_timer_);
    if (parts & kTop) show_top(screen_, strip_open);
    if (parts & kField) show_field(screen_, split(), strip_open);
    if (parts & kFunctions) show_functions(screen_, strip_open);
    if (parts & kBottom) show_bottom(screen_, split());
    if (parts & kKeyNames) show_key_names(screen_);
    if (parts & kStrip) show_strip(screen_, choice_);
}

void MainView::on_clock_tick() {
    if (const time_t now = std::time(nullptr); now != shown_time_) {
        shown_time_ = now;
        changed(kTop);
    }
    if (const AntennaSwitch now = antenna_switch(); now != shown_switch_) {
        shown_switch_ = now;
        changed(kBottom);
    }
    if (touched_split_) changed(kField | kBottom);
}

// ---- Touch

void MainView::on_touch(radio::Touch touch) {
    using Kind = radio::TouchResult::Kind;
    const radio::TouchResult result = radio::touch(touch, touch_state(split()));
    switch (result.kind) {
        case Kind::Nothing: return;
        case Kind::Open: set_choice(touch); return;
        case Kind::Locked:
        case Kind::OnAir:
        case Kind::LinkLost: screen_.show_message(radio::refusal_text(result.kind)); return;
        case Kind::CloseCarrier: radio_model().close_turned_value(); return;
        case Kind::Send: break;
    }
    // First the commands: new values can make the model ask for more, and those answers must be the new ones
    if (const esp_err_t error = uart_write_message(result.commands.data()); error != ESP_OK) {
        ESP_LOGW(kTag, "%s not sent: %s", result.commands.data(), esp_err_to_name(error));
        return;
    }
    show_at_once(result.values);
    if (touch == radio::Touch::Split && result.values.split >= 0) {
        touched_split_ = result.values.split != 0;
        split_touched_at_ = lv_tick_get();
        changed(kField | kBottom);
    }
    close_choice();
}

void MainView::on_option(int option) {
    // The tuner has started or stopped since the strip was drawn. A touch that means stop must not start it
    if (radio_model().transmit().tuner_active() != choice_while_tuning_) return;
    on_touch(touch_of_option(option));
}

void MainView::set_choice(std::optional<radio::Touch> key) {
    choice_ = key;
    choice_while_tuning_ = radio_model().transmit().tuner_active();
    changed(kAllParts);
    update();
}

void MainView::close_choice() {
    if (choice_) set_choice({});
}

void MainView::check_choice() {
    if (!choice_) return;
    const radio::TouchState state = touch_state(split());
    if (!radio::choice_stays_open(*choice_, state)) {
        choice_.reset();
        changed_ = kAllParts;
    } else if (state.tuning != choice_while_tuning_) {
        choice_while_tuning_ = state.tuning;
        screen_.ignore_strip_touch();
    }
}

void MainView::end_touched_split() {
    if (!touched_split_) return;
    if (*touched_split_ == radio_model().vfo().split || lv_tick_elaps(split_touched_at_) >= kSplitAnswerMs) {
        touched_split_.reset();
    }
}
}  // namespace

lv_obj_t *main_view_create() { return main_view().create(); }

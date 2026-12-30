#include "main_view.h"

#include <ctime>
#include <new>
#include <optional>
#include <utility>

#include "antenna_link.h"
#include "cat_parser.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "link_fault.h"
#include "macro_library.h"
#include "main_view_filter.h"
#include "main_view_keys.h"
#include "main_view_parts.h"
#include "main_view_sound.h"
#include "main_view_strip.h"
#include "main_view_values.h"
#include "radio/antenna_choice.h"
#include "radio/choices.h"
#include "radio/radio_subjects.h"
#include "radio/settings_knob.h"
#include "radio_model.h"
#include "remote/remote_client.h"
#include "remote_built.h"
#include "remote_notice.h"
#include "screensaver.h"
#include "sound_built.h"
#include "theme/screen_size.h"
#include "uart.h"
#include "ui.h"

namespace {
constexpr char kTag[] = "MAIN_VIEW";
constexpr uint32_t kClockMs = 200;          // The clock of the chip changes at any moment within a tick
constexpr uint32_t kSplitAnswerMs = 1000;  // The radio answers within a tenth of this
constexpr uint32_t kKnobRestMs = 150;      // As the menu of the settings: what the knob only passes is not sent

using Parts = uint8_t;
constexpr Parts kTop = 1, kField = 2, kFunctions = 4, kBottom = 8, kKeyNames = 16, kStrip = 32,
                kMeters = 64;  // Those of the top panel, which kTop fills too
constexpr Parts kAllParts = kTop | kField | kFunctions | kBottom | kKeyNames | kStrip;
constexpr Parts kBehindStrip = kBottom | kKeyNames;
constexpr Parts kFilter = kTop | kStrip;  // The small one, and the large one in the strip
constexpr Parts kFirst = kTop | kMeters | kField | kStrip;

// Which parts of the screen show a value
struct Source {
    lv_subject_t *subject;
    Parts parts;
};
constexpr Source kSources[] = {
    {&radio_mode_subject, kTop | kFunctions | kBottom | kStrip},
    {&radio_data_mode_subject, kTop | kFunctions | kBottom | kStrip},
    {&radio_vox_subject, kFunctions},
    {&radio_proc_subject, kTop | kFunctions},
    {&radio_preamp_subject, kFunctions},
    {&radio_att_subject, kFunctions},
    {&radio_nr_subject, kFunctions | kStrip},
    {&radio_nb_subject, kFunctions | kStrip},
    {&radio_at_status_subject, kFunctions | kStrip},
    {&radio_transverter_ex056_subject, kFunctions | kStrip},
    {&radio_transverter_enabled_subject, kFunctions | kStrip},
    {&radio_transverter_xo_subject, kStrip},
    {&radio_notch_subject, kFunctions | kFilter},
    {&radio_notch_freq_subject, kFilter},
    {&radio_filter_subject, kFilter},
    {&radio_sh_filter_subject, kFilter},
    {&radio_sl_filter_subject, kFilter},
    {&radio_ssb_filter_mode_subject, kFilter},
    {&radio_ssb_data_filter_mode_subject, kFilter},
    {&radio_cw_bandwidth_subject, kFilter},
    {&radio_cw_shift_hz_subject, kFilter},
    {&radio_cw_pitch_hz_subject, kFilter},
    {&radio_solid_filter_graph_subject, kFilter},
    {&radio_meters_at_top_subject, kTop | kField | kBottom | kKeyNames},  // With Waterfall LARGE it moves the field
    {&radio_beside_filter_subject, kTop},
    {&radio_af_gain_subject, kTop},
    {&radio_lock_subject, kField | kFilter},  // LOCK ends a drag of the filter
    {&radio_second_vfo_shown_subject, kField},
    {&radio_vfo_consolidated_subject, kField | kBottom | kStrip},
    {&radio_if_data_subject, kField | kBottom},
    {&radio_rit_status_subject, kField | kBottom},
    {&radio_xit_status_subject, kField | kBottom},
    {&radio_agc_subject, kBottom | kStrip},
    {&radio_antenna_touch_subject, kBottom},
    {&radio_key_names_shown_subject, kTop | kField | kBottom | kKeyNames},
    {&radio_waterfall_subject, kTop | kField | kBottom | kKeyNames},
    {&radio_deck_size_subject, kField | kBottom | kKeyNames},
    {&radio_sound_gain_subject, kStrip},
    {&radio_sound_contrast_subject, kStrip},
    {&radio_sound_averaging_subject, kStrip},
    {&radio_sound_flatten_subject, kStrip},
    {&radio_sound_speed_subject, kStrip},
    {&radio_antenna_select_subject, kBottom | kStrip},
    {&radio_antenna_state_subject, kBottom | kStrip},
};

class MainView {
public:
    lv_obj_t *create();

private:
    void observe(lv_obj_t *screen);
    template <Parts parts>
    void observe(RadioModel::Part part, lv_obj_t *screen);
    static MainView &of(void *view) { return *static_cast<MainView *>(view); }
    ui::MainScreen::Actions actions();

    // Many values can change at once. The parts are filled one time for all of them, at most once in a frame
    void changed(Parts parts);
    void update();
    void on_clock_tick();

    void on_touch(radio::Touch touch);
    void on_option(int option);
    void apply(const radio::Pick &pick);
    void open_strip(radio::Touch key);
    void open_settings();
    void close_strip();
    void end_strip();
    void check_strip();
    bool tell_knob();
    void work_knob();
    void take_knob(const radio::KnobEvent &event);
    void take_listening_knob(const radio::KnobEvent &event);
    void toggle_listening();
    void choose_marked();
    void open_level();
    void on_link();
    void on_remote(const ui::RemoteStatus &status);
    void tell_antenna_link();
    void strip_changed();
    bool filter_may_change();

public:
    void settings_closed();

private:
    std::optional<bool> split() const {
        if (touched_split_ || !radio_model().vfo().split_known) return touched_split_;
        return radio_model().vfo().split;
    }
    void end_touched_split();

    ui::MainScreen screen_;
    lv_timer_t *frame_timer_ = nullptr;  // Paused while nothing changed
    Parts changed_ = 0;
    Parts deferred_ = 0;       // Of them, those behind a strip or the filter of a knob
    bool rest_waits_ = false;  // The first half of a large change is on the screen

    radio::LinkMonitor::State link_ = radio::LinkMonitor::State::Unknown;
    bool remote_lost_ = false;
    ui::RemoteNotice remote_notice_;
    time_t shown_time_ = 0;
    AntennaSwitch shown_switch_;

    MainViewStrip strip_;
    MainViewFilter filter_;
    MainViewSound sound_;
    bool strip_changed_ = false;  // Since the last update

    // The SHIFT/WIDTH knob of ARCI: in the strip, or for the listening filter
    enum class Knob : uint8_t { Radio, Strip, Listening };
    lv_timer_t *knob_timer_ = nullptr;  // Paused while ARCI keeps the knob
    Knob told_knob_ = Knob::Radio;      // What ARCI was told
    bool in_settings_ = false;          // They have the knob then
    uint32_t told_knob_at_ = 0, knob_turned_at_ = 0;
    radio::KnobSpeed knob_speed_;

    // The split as it was touched. The parser does not repeat an equal state, so a radio that refuses is only
    // seen by the time that went by
    std::optional<bool> touched_split_;
    uint32_t split_touched_at_ = 0;
};

MainView *s_view = nullptr;  // In PSRAM: 15 KB. Never deleted

MainView &main_view() { return *s_view; }

lv_obj_t *MainView::create() {
    lv_obj_t *screen = screen_.create(actions());
    frame_timer_ = lv_timer_create(
        [](lv_timer_t *timer) { of(lv_timer_get_user_data(timer)).update(); }, ui::kFrameMs, this);
    lv_timer_create([](lv_timer_t *timer) { of(lv_timer_get_user_data(timer)).on_clock_tick(); },
                    kClockMs, this);
    knob_timer_ = lv_timer_create(
        [](lv_timer_t *timer) { of(lv_timer_get_user_data(timer)).work_knob(); }, ui::kFrameMs, this);
    lv_timer_pause(knob_timer_);
    filter_.create({[](void *view) { of(view).changed(kFilter); }, this});
    if constexpr (kSoundBuilt) sound_.create(screen);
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
        macro_library_changed_subject(), [](lv_observer_t *, lv_subject_t *) { main_view().changed(kKeyNames | kStrip); }, screen,
        nullptr);
    // The next touch could be meant to wake the display, so TUNE must not wait for it
    lv_subject_add_observer_obj(
        &radio_backlight_subject, [](lv_observer_t *, lv_subject_t *) { main_view().close_strip(); }, screen, nullptr);
    observe<kMeters>(Part::Meters, screen);
    radio_model().observe(
        Part::TurnedValue,
        [](lv_observer_t *, lv_subject_t *) {
            main_view().filter_.on_turned_value();
            main_view().changed(kFilter);
        },
        screen);
    observe<kField | kBottom>(Part::Vfo, screen);
    observe<kAllParts>(Part::Transmit, screen);
    observe<kTop>(Part::SignalHistory, screen);
    radio_model().observe(Part::Transmit, [](lv_observer_t *, lv_subject_t *) { main_view().tell_antenna_link(); }, screen);
    lv_subject_add_observer_obj(
        &radio_antenna_not_switched_subject,
        [](lv_observer_t *, lv_subject_t *times) {
            if (lv_subject_get_int(times) > 0) main_view().screen_.show_message(radio::kNotSwitched);
        },
        screen, nullptr);
    radio_model().observe(Part::Link, [](lv_observer_t *, lv_subject_t *) { main_view().on_link(); }, screen);
    if constexpr (kRemoteBuilt) {
        remote_observe([](lv_observer_t *, lv_subject_t *) { main_view().on_remote(remote_status()); }, screen);
    }
}

ui::MainScreen::Actions MainView::actions() {
    using radio::Touch;
    using ui::FilterHandle;
    return {
        .function_key = {[](void *view, ui::FunctionKey key) { of(view).on_touch(touch_of(key)); }, this},
        .bottom_key = {[](void *view, ui::BottomKey key) { of(view).on_touch(touch_of(key)); }, this},
        .open_filter = {[](void *view) { of(view).on_touch(Touch::Filter); }, this},
        .open_settings = {[](void *view) { of(view).open_settings(); }, this},
        .open_bands = {[](void *view) { of(view).on_touch(Touch::Band); }, this},
        .open_macros = {[](void *view) { of(view).on_touch(Touch::Macros); }, this},
        .open_waterfall = {[](void *view) { of(view).on_touch(Touch::Waterfall); }, this},
        .choose = {[](void *view, int option) { of(view).on_option(option); }, this},
        .close_strip = {[](void *view) { of(view).close_strip(); }, this},
        .large_filter = {
            .hold = {[](void *view, FilterHandle handle) { if (of(view).filter_may_change()) of(view).filter_.hold(handle); }, this},
            .pull = {[](void *view, float distance, float per_hz) { of(view).filter_.pull(distance, per_hz); }, this},
            .release = {[](void *view) { of(view).filter_.release(); }, this},
            .choose_filter = {[](void *view, int option) { of(view).on_option(option); }, this},
            .choose_notch = {[](void *view, int option) { of(view).on_option(option); }, this},
            .step_notch = {[](void *view, int steps) { if (of(view).filter_may_change()) of(view).filter_.step_notch(steps); }, this},
            .listen = {[](void *view) { of(view).toggle_listening(); }, this},
        },
    };
}

void MainView::changed(Parts parts) {
    changed_ |= parts;
    lv_timer_resume(frame_timer_);
}

void MainView::update() {
    if ((changed_ & ~deferred_) == kMeters) {  // Up to 55 times a second, and nothing else follows them
        changed_ &= ~kMeters;
        lv_timer_pause(frame_timer_);
        show_meters(screen_);
        return;
    }
    screen_.arrange(key_names_shown(), waterfall_shown(), meters_at_top(), deck_size());
    end_touched_split();
    check_strip();
    filter_.update(strip_.key());
    radio_model().set_screen_busy(filter_.changing());
    tell_knob();
    const bool strip_open = strip_.key().has_value(), covered = strip_open || filter_.covers_rows();
    const Parts later = covered ? kBehindStrip : 0;  // Until it closes: nobody sees them
    Parts parts = changed_ & ~later;
    // A transmission changes nearly all: too much for one picture, so its rows follow in the next one.
    // With a strip that opens or closes all belongs together
    rest_waits_ = !rest_waits_ && (parts & kField) && (parts & kFunctions) && !strip_changed_;
    if (rest_waits_) parts &= kFirst;
    changed_ &= ~parts;
    deferred_ = changed_ & later;
    strip_changed_ = false;
    if (!rest_waits_) lv_timer_pause(frame_timer_);
    if (parts & kTop) {
        show_top(screen_, filter_, strip_open);
    } else if (parts & kMeters) {
        show_meters(screen_);
    }
    if (parts & kField) show_field(screen_, split(), strip_.typed(), strip_open);
    if (parts & kFunctions) show_functions(screen_, strip_open);
    if (parts & kBottom) show_bottom(screen_, split());
    if (parts & kKeyNames) show_key_names(screen_);
    if (parts & kStrip) {
        screen_.show_strip(strip_.key() ? strip_.data(choice_state(split())) : ui::StripData{});
        ui::LargeFilterData filter = filter_.large_filter();
        if (strip_.key() == radio::Touch::Notch) filter.marked = strip_.marked().value_or(-1);
        screen_.show_large_filter(filter);
        screen_.show_sound_strip(strip_.sound_data());
    }
    if constexpr (kSoundBuilt) sound_.update(filter_.readings(), covered);
}

// While the link was lost ARCI could get other macros, and the names above the keys would be the old ones
void MainView::on_link() {
    using State = radio::LinkMonitor::State;
    const State before = std::exchange(link_, radio_model().link());
    if (before == State::Lost && link_ != State::Lost) macro_library_ask_later();
    tell_antenna_link();
    changed(kAllParts);
}

// The call to the radio unit came up or went down, or the client tells why it failed
void MainView::on_remote(const ui::RemoteStatus &status) {
    if (const char *message = remote_notice_.take(status)) screen_.show_message(message);
    changed(kFilter);  // The listening filter is only there while the call is up
    if (const bool lost = ui::remote_lost(status); lost != std::exchange(remote_lost_, lost)) {
        tell_antenna_link();
        changed(kAllParts);
    }
}

// It sends in another task, which cannot ask the model
void MainView::tell_antenna_link() {
    const radio::TouchState state = touch_state(split());
    antenna_link_allow_switching(state.link && !state.remote_lost && state.transmit_known && !state.transmitting &&
                                 !state.tuning);
}

void MainView::on_clock_tick() {
    if (const time_t now = std::time(nullptr); now != shown_time_) {
        shown_time_ = now;
        changed(kTop);
    }
    if (const AntennaSwitch now = antenna_switch(); now != shown_switch_) {
        shown_switch_ = now;
        changed(kBottom | kStrip);
    }
    if (touched_split_ && lv_tick_elaps(split_touched_at_) >= kSplitAnswerMs) changed(kField | kBottom);
}

// ---- Touch

bool send(const char *commands) {
    const esp_err_t error = uart_write_message(commands);
    if (error != ESP_OK) ESP_LOGW(kTag, "%s not sent: %s", commands, esp_err_to_name(error));
    return error == ESP_OK;
}

void MainView::on_touch(radio::Touch touch) {
    using Kind = radio::TouchResult::Kind;
    const radio::TouchResult result = radio::touch(touch, touch_state(split()));
    switch (result.kind) {
        case Kind::Nothing: return;
        case Kind::Open: open_strip(touch); return;
        case Kind::Locked:
        case Kind::OnAir:
        case Kind::TransmitUnknown:
        case Kind::NoArci:
        case Kind::RemoteLost: screen_.show_message(radio::refusal_text(result.kind)); return;
        case Kind::CloseCarrier: radio_model().close_turned_value(); return;
        case Kind::Send: break;
    }
    // First the commands: new values can make the model ask for more, and those answers must be the new ones
    if (!send(result.commands.data())) return;
    show_at_once(result.values);
    if (touch == radio::Touch::Split && result.values.split >= 0) {
        touched_split_ = result.values.split != 0;
        split_touched_at_ = lv_tick_get();
        changed(kField | kBottom);
    }
}

void MainView::on_option(int option) {
    strip_.forget_mark();
    apply(strip_.pick(option, choice_state(split())));
    changed(kField | kStrip);  // It could be a digit
}

void MainView::apply(const radio::Pick &pick) {
    using Kind = radio::TouchResult::Kind;
    if (pick.kind == Kind::Send) {
        if (!send(pick.commands.data())) return;
        show_at_once(pick);
    }
    if (pick.server_antenna != 0) antenna_link_select(static_cast<uint8_t>(pick.server_antenna));
    if (pick.message[0] != 0) screen_.show_message(pick.message);
    if (pick.kind == Kind::Open) open_strip(radio::Touch::Frequency);
    if (pick.closes) close_strip();
}

// ARCI's knob gets the level that belongs to the strip. A value it had open before has nothing to do with this strip
void MainView::open_strip(radio::Touch key) {
    const radio::ChoiceState state = choice_state(split());
    if (const char *reason = radio::why_not_offered(key, state.touch.cat_mode)) {
        screen_.show_message(reason);
        return;
    }
    const char *level = radio::choice(key, state).open_level;
    if (level[0] == 0 || !send(level)) radio_model().close_turned_value();
    strip_.open(key, state);
    if (key == radio::Touch::Macros) macro_library_check_f_keys();
    strip_changed();
    work_knob();
    update();
}

void MainView::close_strip() {
    if (!strip_.key()) return;
    end_strip();
    update();
}

// Its level goes with it. Another value of ARCI was opened at the console, and the hand is still there
void MainView::end_strip() {
    const std::optional<radio::Control> open = radio_model().open_in_arci();
    const bool its_level = open && strip_.has_level(*open);
    if (strip_.key() == radio::Touch::Macros) macro_library_stop_f_key_check();
    strip_.close();
    work_knob();
    strip_changed();
    if (its_level && radio_model().link() == radio::LinkMonitor::State::Connected) radio_model().close_turned_value();
}

void MainView::open_settings() {
    filter_.forget();
    radio_model().close_turned_value();
    changed(kFilter);
    in_settings_ = true;
    tell_knob();
    ui_show_settings();
}

// The settings had the knob. It goes back to ARCI, or at once to what wants it here
void MainView::settings_closed() {
    in_settings_ = false;
    told_knob_ = Knob::Radio;
    if (!tell_knob()) send(radio::kSettingsClosed);
    changed(kFilter);  // A setting of the listening filter may be another one, also while the radio is quiet
}

void MainView::strip_changed() {
    filter_.forget();
    strip_changed_ = true;
    changed(kAllParts);
}

void MainView::check_strip() {
    if (!strip_.key()) {
        strip_.note_frequency(*static_cast<const radio::VfoState *>(lv_subject_get_pointer(&radio_vfo_consolidated_subject)));
        return;
    }
    const radio::ChoiceState state = choice_state(split());
    strip_.note_frequency(state.vfo);
    // The strip of the sound has nothing to show without the picture
    const bool no_picture = strip_.key() == radio::Touch::Waterfall &&
                            (waterfall_shown() == ui::Waterfall::Off || radio_state() == ui::RadioState::Off);
    if (!strip_.still_offered(state) || no_picture) {
        end_strip();
    } else if (strip_.take_new_meaning(state)) {
        screen_.ignore_strip_touch();
    }
}

// ---- The SHIFT/WIDTH knob of ARCI in an open strip and for the listening filter

// ARCI sends the knob here for as long as it hears what it is for. False: it is for the filter of the radio
bool MainView::tell_knob() {
    if (in_settings_) {  // Which tell ARCI themselves
        told_knob_ = Knob::Radio;
        lv_timer_pause(knob_timer_);
        return false;
    }
    const Knob wanted = strip_.takes_knob() ? Knob::Strip : filter_.knob_listens() ? Knob::Listening : Knob::Radio;
    if (wanted == Knob::Radio) {
        if (std::exchange(told_knob_, wanted) != Knob::Radio) send(radio::kStripClosed);
        lv_timer_pause(knob_timer_);
        return false;
    }
    const bool other = wanted != told_knob_;
    if (other) {
        while (cat_take_knob_event().kind != radio::KnobEvent::Kind::None) {}  // From after the last time
    }
    if (other || lv_tick_elaps(told_knob_at_) >= radio::kTellOpenMs) {
        told_knob_ = wanted;
        told_knob_at_ = lv_tick_get();
        send(wanted == Knob::Strip ? radio::kStripOpen : radio::kListening);
    }
    lv_timer_resume(knob_timer_);
    return true;
}

void MainView::work_knob() {
    if (!tell_knob()) return;
    while (told_knob_ != Knob::Radio) {
        const radio::KnobEvent event = cat_take_knob_event();
        if (event.kind == radio::KnobEvent::Kind::None) break;
        told_knob_ == Knob::Strip ? take_knob(event) : take_listening_knob(event);
    }
    if (strip_.chooses_by_turning() && strip_.marked() && lv_tick_elaps(knob_turned_at_) >= kKnobRestMs) choose_marked();
}

// As the radio's filter with the knob: WIDTH and SHIFT turn it, held brings the usual one. A push means nothing
void MainView::take_listening_knob(const radio::KnobEvent &event) {
    using Kind = radio::KnobEvent::Kind;
    screensaver_request_wake();
    const int speed = knob_speed_.steps(event);
    switch (event.kind) {
        case Kind::Width: filter_.turn_width(event.clicks); break;
        case Kind::Shift: filter_.turn_shift(event.clicks, speed); break;
        case Kind::Hold: filter_.reset_listening(); break;
        case Kind::Push:
        case Kind::None: break;
    }
}

void MainView::toggle_listening() {
    if (!filter_may_change()) return;
    if (!filter_.toggle_listening() && radio_model().transmit().transmitting()) {
        screen_.show_message(radio::refusal_text(radio::TouchResult::Kind::OnAir));
    }
}

void MainView::take_knob(const radio::KnobEvent &event) {
    using Kind = radio::KnobEvent::Kind;
    screensaver_request_wake();  // Also starts the time until the screen goes off again. A dark one has no strip
    switch (event.kind) {
        case Kind::None: return;
        case Kind::Width:
            strip_.turn(event.clicks, choice_state(split()));
            knob_turned_at_ = lv_tick_get();
            changed(kStrip);
            return;
        case Kind::Shift: open_level(); return;
        case Kind::Hold: close_strip(); return;
        case Kind::Push: break;
    }
    if (!strip_.marked() || strip_.chooses_by_turning()) {
        if (strip_.marked()) choose_marked();
        close_strip();
        return;
    }
    apply(strip_.pick(*strip_.marked(), choice_state(split())));
    changed(kField | kStrip);
}

// As a touch, but the strip stays open, so that the knob can go on. ARCI keeps no level of what is off now
void MainView::choose_marked() {
    const radio::ChoiceState state = choice_state(split());
    const int option = *strip_.marked();
    strip_.forget_mark();
    changed(kStrip);
    if (option == radio::choice(*strip_.key(), state).chosen) return;
    radio::Pick pick = strip_.pick(option, state);
    pick.closes = false;
    apply(pick);
    const std::optional<radio::Control> open = radio_model().open_in_arci();
    const bool has_level = radio::choice(*strip_.key(), choice_state(split())).open_level[0] != 0;
    if (!has_level && open && strip_.has_level(*open)) radio_model().close_turned_value();
}

// ARCI only sends SHIFT here when it has no level open. It closes one that was not turned for some seconds
void MainView::open_level() {
    const char *level = radio::choice(*strip_.key(), choice_state(split())).open_level;
    if (level[0] != 0) send(level);
}

bool MainView::filter_may_change() {
    const std::optional<radio::Pick> refusal = radio::refused(radio::Touch::Filter, choice_state(split()));
    if (refusal) screen_.show_message(refusal->message);
    return !refusal;
}

void MainView::end_touched_split() {
    if (!touched_split_) return;
    if (*touched_split_ == radio_model().vfo().split || lv_tick_elaps(split_touched_at_) >= kSplitAnswerMs) {
        touched_split_.reset();
    }
}
}  // namespace

lv_obj_t *main_view_create() {
    void *memory = heap_caps_aligned_alloc(alignof(MainView), sizeof(MainView), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (memory == nullptr) {
        ESP_LOGE(kTag, "No memory for the main screen");
        return nullptr;
    }
    s_view = new (memory) MainView();
    return s_view->create();
}

void main_view_settings_closed() { main_view().settings_closed(); }

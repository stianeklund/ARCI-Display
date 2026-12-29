#include "settings_view.h"

#include <memory>
#include <utility>

#include "cat_parser.h"
#include "esp_log.h"
#include "esp_system.h"
#include "macro_library.h"
#include "radio/antenna_choice.h"
#include "radio/radio_subjects.h"
#include "radio/section_questions.h"
#include "radio/settings_knob.h"
#include "radio_settings.h"
#include "remote/remote_client.h"
#include "remote/remote_view.h"
#include "remote_built.h"
#include "screensaver.h"
#include "settings/section_display.h"
#include "settings_storage.h"
#include "settings_view_changes.h"
#include "settings_view_values.h"
#include "uart.h"
#include "ui.h"

namespace {
using ui::Reason;
using ui::Section;

constexpr char kTag[] = "SETTINGS_VIEW";
// Everything on the screen is read again this often. Equal values draw nothing
constexpr uint32_t kShowMs = 50;

const char *questions_of(Section section) {
    switch (section) {
        case Section::Antennas: return radio::kAntennaQuestions;
        case Section::Cw: return kRemoteBuilt ? radio::kCwClientQuestions : radio::kCwQuestions;
        case Section::Audio: return radio::kAudioQuestions;
        case Section::Cat: return radio::kCatQuestions;
        default: return nullptr;
    }
}

// Kept until the next restart
ui::SettingsMemory &memory() {
    static ui::SettingsMemory memory;
    return memory;
}

class SettingsView {
public:
    SettingsView();
    ~SettingsView();
    SettingsView(const SettingsView &) = delete;
    SettingsView &operator=(const SettingsView &) = delete;

    bool closed() const { return closed_; }

private:
    ui::SettingsScreen::Actions actions();
    void open(Section section);
    void show();
    void change(int row, int value);
    void refresh_macros();
    void tell_refreshed();
    void restart();
    void restart_when_saved();
    void close();
    void tell_open();
    void take_knob();
    void tick();

    ui::SettingsScreen screen_;
    Section section_ = memory().page;
    lv_timer_t *timer_ = nullptr;
    int antennas_not_switched_ = lv_subject_get_int(&radio_antenna_not_switched_subject);
    radio::KnobSpeed knob_speed_;
    uint32_t told_open_at_ = 0;
    bool refreshing_macros_ = false;  // By the key. Opening the page asks without a word
    bool restarting_ = false;
    bool closed_ = false;
};

std::unique_ptr<SettingsView> &settings_view() {
    static std::unique_ptr<SettingsView> view;
    return view;
}

SettingsView::SettingsView() {
    while (cat_take_knob_event().kind != radio::KnobEvent::Kind::None) {}  // From after the last time
    tell_open();
    bool usb_sound = false;
    if constexpr (kRemoteBuilt) usb_sound = remote_now().usb_sound;
    lv_obj_t *screen = screen_.create(actions(), memory(), kRemoteBuilt, usb_sound);
    open(section_);
    timer_ = lv_timer_create(
        [](lv_timer_t *timer) {
            auto &view = *static_cast<SettingsView *>(lv_timer_get_user_data(timer));
            if (view.closed()) settings_view().reset();
            else view.tick();
        },
        kShowMs, this);
    // A touch meant to wake the display must not answer a question
    lv_subject_add_observer_obj(
        &radio_backlight_subject,
        [](lv_observer_t *observer, lv_subject_t *level) {
            auto &view = *static_cast<SettingsView *>(lv_observer_get_user_data(observer));
            if (lv_subject_get_int(level) == 0) view.screen_.close_questions();
        },
        screen, this);
    lv_screen_load(screen);
}

SettingsView::~SettingsView() { lv_timer_delete(timer_); }

ui::SettingsScreen::Actions SettingsView::actions() {
    ui::SettingsScreen::Actions actions = {
        .open = {[](void *view, Section section) { static_cast<SettingsView *>(view)->open(section); }, this},
        .change = {[](void *view, int row, int value) { static_cast<SettingsView *>(view)->change(row, value); }, this},
        .restart = {[](void *view) { static_cast<SettingsView *>(view)->restart(); }, this},
        .close = {[](void *view) { static_cast<SettingsView *>(view)->close(); }, this},
        .macros = {.save = {[](void *view, const ui::MacroTexts &texts) {
                                if (macro_library_save(texts.id, texts.name, texts.command) != radio::MacroError::None) {
                                    ESP_LOGW(kTag, "Macro %u not saved: its texts are not valid", texts.id);
                                }
                                static_cast<SettingsView *>(view)->show();
                            }, this},
                   .move = {[](void *view, uint8_t id, int place) {
                                macro_library_move(id, place);
                                static_cast<SettingsView *>(view)->show();
                            }, this},
                   .erase = {[](void *view, uint8_t id) {
                                 macro_library_erase(id);
                                 static_cast<SettingsView *>(view)->show();
                             }, this},
                   .refresh = {[](void *view) { static_cast<SettingsView *>(view)->refresh_macros(); }, this},
                   .refused = {[](void *view) {
                                   static_cast<SettingsView *>(view)->screen_.show_refusal(Reason::NoArci);
                               }, this}},
    };
    if constexpr (kRemoteBuilt) {
        actions.save_remote = {[](void *context, const ui::RemoteDraft &draft) {
                                   auto &view = *static_cast<SettingsView *>(context);
                                   remote_save(view.screen_, draft);
                                   view.show();
                               }, this};
    }
    return actions;
}

void SettingsView::open(Section section) {
    section_ = section;
    refreshing_macros_ = false;
    screen_.open(section);
    radio_settings().open_section(questions_of(section));
    if (section == Section::Macros) macro_library_ask();  // Not every ARCI announces what is changed at a PC
    if constexpr (kRemoteBuilt) {
        if (section == Section::Remote) remote_refresh_status();
    }
    show();
}

void SettingsView::show() {
    screen_.show_mark(state_mark());
    show_section(screen_, section_);
}

void SettingsView::change(int row, int value) {
    if (section_ == Section::Display && row == static_cast<int>(ui::DisplayRow::Restart)) {
        if (radio_access().transmitting) screen_.show_refusal(Reason::OnAir);
        else screen_.ask_restart();
        return;
    }
    if constexpr (kRemoteBuilt) {
        if (section_ == Section::Remote) {
            remote_row_touched(screen_, static_cast<ui::RemoteRow>(row), value);
            show();
            return;
        }
    }
    if (const Reason reason = change_setting(section_, row, value); reason != Reason::None) screen_.show_refusal(reason);
    show();
}

void SettingsView::refresh_macros() {
    macro_library_ask();
    refreshing_macros_ = true;
    show();
}

void SettingsView::tell_refreshed() {
    const MacroAnswers answers = macro_library_answers();
    if (answers == MacroAnswers::Waiting) return;
    refreshing_macros_ = false;
    screen_.show_toast(answers == MacroAnswers::All ? "UPDATED" : "NO ANSWER");
}

void SettingsView::restart() {
    if (radio_access().transmitting) {
        screen_.show_refusal(Reason::OnAir);
        return;
    }
    screen_.show_toast("RESTARTING");
    restarting_ = true;
}

// A change of the last second may not be in the flash yet. That is written in another task
void SettingsView::restart_when_saved() {
    if (!screen_.asks_restart()) {
        restarting_ = false;
        screen_.show_toast("");
    } else if (radio_access().transmitting) {
        restarting_ = false;
        screen_.show_refusal(Reason::OnAir);
    } else if (settings_save_pending()) {
        screen_.show_toast("RESTARTING");  // So that it stays
    } else {
        esp_restart();
    }
}

void SettingsView::close() {
    radio_settings().open_section(nullptr);
    if (uart_write_message(radio::kSettingsClosed) != ESP_OK) ESP_LOGW(kTag, "ARCI keeps the knob here for some seconds");
    ui_show_main();
    // The finger is still on CLOSE. Without this it would press what the main screen has there. The knob has no finger
    if (lv_indev_t *finger = lv_indev_active(); finger != nullptr) lv_indev_wait_release(finger);
    // This runs in a callback of the screen, so the timer deletes it
    closed_ = true;
    lv_timer_ready(timer_);
}

// ARCI sends the knob here for as long as it hears this
void SettingsView::tell_open() {
    told_open_at_ = lv_tick_get();
    if (uart_write_message(radio::kSettingsOpen) != ESP_OK) ESP_LOGW(kTag, "ARCI not told that the settings are open");
}

void SettingsView::take_knob() {
    using Kind = radio::KnobEvent::Kind;
    for (radio::KnobEvent event; !closed_ && (event = cat_take_knob_event()).kind != Kind::None;) {
        const bool dark = screensaver_is_active();
        screensaver_request_wake();  // Also starts the time until the screen goes off again
        const int speed = knob_speed_.steps(event);
        if (dark) continue;  // As a touch, it only wakes the display
        switch (event.kind) {
            case Kind::None: break;
            case Kind::Width: screen_.turn_width(event.clicks); break;
            case Kind::Shift: screen_.turn_shift(event.clicks, speed); break;
            case Kind::Push: screen_.push_knob(); break;
            case Kind::Hold: screen_.hold_knob(); break;
        }
    }
}

void SettingsView::tick() {
    take_knob();
    if (closed_) return;
    if (lv_tick_elaps(told_open_at_) >= radio::kTellOpenMs) tell_open();
    if (restarting_) restart_when_saved();
    if (refreshing_macros_) tell_refreshed();
    const int not_switched = lv_subject_get_int(&radio_antenna_not_switched_subject);
    if (std::exchange(antennas_not_switched_, not_switched) != not_switched) screen_.show_toast(radio::kNotSwitched);
    show();
}
}  // namespace

void settings_view_open() {
    std::unique_ptr<SettingsView> &view = settings_view();
    if (view != nullptr && !view->closed()) return;
    view.reset();
    view = std::make_unique<SettingsView>();
}

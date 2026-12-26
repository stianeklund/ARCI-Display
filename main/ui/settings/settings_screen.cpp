#include "settings/settings_screen.h"

#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_main_screen.h"
#include "settings/section_meters.h"

namespace ui {
namespace {

constexpr uint32_t kToastMs = 1400;

std::span<const RowSpec> specs_of(Section section) {
    switch (section) {
        case Section::MainScreen: return main_screen_specs();
        case Section::Meters: return meters_specs();
        case Section::Display: return display_specs();
        case Section::Cw: return cw_specs();
        case Section::Audio: return audio_specs();
        case Section::Cat: return cat_specs();
        case Section::Antennas:  // These two have pages of their own
        case Section::Macros: break;
    }
    return {};
}

const char *text_of(Reason reason) {
    switch (reason) {
        case Reason::None: break;
        case Reason::Locked: return "LOCKED";
        case Reason::OnAir: return "ON AIR";
        case Reason::TransmitUnknown: return "TX UNKNOWN";
        case Reason::LinkLost: return "LINK LOST";
        case Reason::RadioOff: return "RADIO OFF";
    }
    return "";
}

}  // namespace

SettingsScreen::~SettingsScreen() {
    if (toast_end_ != nullptr) lv_timer_delete(toast_end_);
    macros_.close();
    if (screen_ != nullptr) lv_obj_delete(screen_);
}

lv_obj_t *SettingsScreen::create(const Actions &actions) {
    actions_ = actions;
    screen_ = create_screen();
    frame_.create(screen_, actions.open, actions.close);
    toast_end_ = lv_timer_create(
        [](lv_timer_t *timer) {
            auto &screen = *static_cast<SettingsScreen *>(lv_timer_get_user_data(timer));
            screen.toast_ = "";
            screen.show_toast_or_message();
            lv_timer_pause(timer);
        },
        kToastMs, this);
    lv_timer_pause(toast_end_);
    return screen_;
}

void SettingsScreen::open(Section section) {
    rows_.close();
    antennas_.reset();
    macros_.close();
    toast_ = "";
    show_message({});
    frame_.show_section(section);
    if (section == Section::Antennas) {
        antennas_ = std::make_unique<AntennasPage>();
        antennas_->create(screen_, actions_.change);
    } else if (section == Section::Macros) {
        macros_.open(screen_, actions_.macros);
    } else {
        rows_.open(screen_, specs_of(section), actions_.change);
    }
}

void SettingsScreen::show(std::span<const RowValue> rows) {
    rows_.show(rows);
    show_message(message_for(rows));
}

void SettingsScreen::show(const AntennasValues &values) {
    if (antennas_ == nullptr) return;
    antennas_->show(values);
    show_message(antennas_message(values));
}

void SettingsScreen::show(const MacrosData &data) { macros_.show(data); }

void SettingsScreen::show_mark(StateMark mark) {
    if (mark == mark_) return;
    mark_ = mark;
    frame_.show_mark(mark);
    macros_.show_mark(mark);
    if (question_ != nullptr) question_->show_mark(mark);
}

void SettingsScreen::show_message(const Message &message) {
    message_ = message;
    show_toast_or_message();
}

void SettingsScreen::show_toast(const char *text) {
    toast_ = text;
    show_toast_or_message();
    lv_timer_reset(toast_end_);
    lv_timer_resume(toast_end_);
}

void SettingsScreen::show_refusal(Reason reason) { show_toast(text_of(reason)); }

void SettingsScreen::show_toast_or_message() {
    frame_.show_message(*toast_ != 0 ? Message{toast_, MessageKind::Toast} : message_);
    macros_.show_message(toast_);
    if (question_ != nullptr) question_->show_message(toast_);
}

void SettingsScreen::ask_restart() {
    question_ = std::make_unique<Question>();
    question_->create(screen_, {.title = "Restart the display?", .yes = "RESTART"}, actions_.restart,
                      {[](void *screen) { static_cast<SettingsScreen *>(screen)->question_.reset(); }, this});
    question_->show_mark(mark_);
}

void SettingsScreen::close_questions() {
    question_.reset();
    macros_.close_question();
}

}  // namespace ui

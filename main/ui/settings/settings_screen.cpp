#include "settings/settings_screen.h"

#include "remote_built.h"
#include "settings/remote_editor.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_main_screen.h"
#include "settings/section_meters.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"

namespace ui {
namespace {

constexpr uint32_t kToastMs = 1400;

std::span<const RowSpec> specs_of(Section section, bool with_remote) {
    if constexpr (kRemoteBuilt) {
        if (with_remote && section == Section::Cw) return cw_client_specs();
        if (with_remote && section == Section::Audio) return audio_client_specs();
        if (section == Section::Remote) return remote_specs();
    }
    switch (section) {
        case Section::MainScreen: return main_screen_specs();
        case Section::Meters: return meters_specs();
        case Section::Display: return display_specs();
        case Section::Cw: return cw_specs();
        case Section::Audio: return audio_specs();
        case Section::Cat: return cat_specs();
        case Section::Antennas:  // These two have pages of their own
        case Section::Macros:
        case Section::Remote: break;  // Above
    }
    return {};
}

const char *text_of(Reason reason) {
    switch (reason) {
        case Reason::None: break;
        case Reason::Locked: return "LOCKED";
        case Reason::OnAir: return "ON AIR";
        case Reason::TransmitUnknown: return "TX UNKNOWN";
        case Reason::NoArci: return "NO ARCI";
        case Reason::RemoteLost: return "REMOTE LOST";
        case Reason::RadioOff: return "RADIO OFF";
        case Reason::ConnectionOn: return "CONNECTION IS ON";
    }
    return "";
}

}  // namespace

SettingsScreen::~SettingsScreen() {
    if (toast_end_ != nullptr) lv_timer_delete(toast_end_);
    macros_.close();
    if (screen_ != nullptr) lv_obj_delete(screen_);
}

lv_obj_t *SettingsScreen::create(const Actions &actions, bool with_remote) {
    actions_ = actions;
    with_remote_ = with_remote;
    screen_ = create_screen();
    frame_.create(screen_, actions.open, actions.close, with_remote);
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
    remote_editor_.reset();
    toast_ = "";
    show_message({});
    frame_.show_section(section);
    if (section == Section::Antennas) {
        antennas_ = std::make_unique<AntennasPage>();
        antennas_->create(screen_, actions_.change);
    } else if (section == Section::Macros) {
        macros_.open(screen_, actions_.macros);
    } else {
        rows_.open(screen_, specs_of(section, with_remote_), actions_.change);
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

void SettingsScreen::edit_remote(const RemoteDraft &draft) {
    if constexpr (kRemoteBuilt) {
        auto editor = std::make_unique<RemoteEditor>();
        editor->create(screen_, draft, {[](void *context, RemoteEditor::Press press) {
                           auto &screen = *static_cast<SettingsScreen *>(context);
                           if (press == RemoteEditor::Press::Cancel) {
                               screen.remote_editor_.reset();
                           } else {
                               const auto &open = static_cast<const RemoteEditor &>(*screen.remote_editor_);
                               screen.actions_.save_remote(open.draft());
                           }
                       }, this});
        editor->show_mark(mark_);
        remote_editor_ = std::move(editor);
    }
}

void SettingsScreen::show_mark(StateMark mark) {
    if (mark == mark_) return;
    mark_ = mark;
    frame_.show_mark(mark);
    macros_.show_mark(mark);
    if (question_ != nullptr) question_->show_mark(mark);
    if (kRemoteBuilt && remote_editor_ != nullptr) remote_editor_->show_mark(mark);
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
    if (kRemoteBuilt && remote_editor_ != nullptr) remote_editor_->show_message(toast_);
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

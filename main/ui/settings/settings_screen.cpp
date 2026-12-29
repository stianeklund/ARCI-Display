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
// Without this, a turn over the menu would create each page and ask the radio for its values
constexpr uint32_t kKnobRestMs = 150;

constexpr char kUseTouch[] = "TOUCH ONLY";

std::span<const RowSpec> specs_of(Section section, bool with_remote, bool usb_sound) {
    if constexpr (kRemoteBuilt) {
        if (with_remote && section == Section::Cw) return cw_client_specs(usb_sound);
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
    if (open_marked_ != nullptr) lv_timer_delete(open_marked_);
    macros_.close();
    if (screen_ != nullptr) lv_obj_delete(screen_);
}

lv_obj_t *SettingsScreen::create(const Actions &actions, bool with_remote, bool usb_sound) {
    actions_ = actions;
    with_remote_ = with_remote;
    usb_sound_ = usb_sound;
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
    open_marked_ = lv_timer_create(
        [](lv_timer_t *timer) {
            const auto &screen = *static_cast<SettingsScreen *>(lv_timer_get_user_data(timer));
            lv_timer_pause(timer);
            screen.actions_.open(screen.marked_);
        },
        kKnobRestMs, this);
    lv_timer_pause(open_marked_);
    return screen_;
}

void SettingsScreen::open(Section section) {
    rows_.close();
    antennas_.reset();
    macros_.close();
    remote_editor_.reset();
    toast_ = "";
    show_message({});
    section_ = marked_ = section;
    lv_timer_pause(open_marked_);
    frame_.show_section(section);
    if (section == Section::Antennas) {
        antennas_ = std::make_unique<AntennasPage>();
        antennas_->create(screen_, actions_.change);
    } else if (section == Section::Macros) {
        macros_.open(screen_, actions_.macros);
    } else {
        rows_.open(screen_, specs_of(section, with_remote_, usb_sound_), {on_row, this});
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

// ---- The knob

// By a finger or the knob. The bar goes where the finger is, when there is one
void SettingsScreen::on_row(void *context, int row, int value) {
    auto &screen = *static_cast<SettingsScreen *>(context);
    if (screen.knob_used_ && screen.section_ != Section::Remote) screen.mark_row(row);
    screen.actions_.change(row, value);
}

// Or SettingRows::kNoRow: back to the menu
void SettingsScreen::mark_row(int row) {
    marked_ = section_;
    lv_timer_pause(open_marked_);
    rows_.mark(row);
    frame_.show_knob(section_, row == SettingRows::kNoRow);
}

void SettingsScreen::mark_section(Section section) {
    marked_ = section;
    frame_.show_knob(section, true);
    lv_timer_reset(open_marked_);
    if (section == section_) lv_timer_pause(open_marked_);
    else lv_timer_resume(open_marked_);
}

// The knob must not take away a text that is being typed
bool SettingsScreen::needs_touch() {
    const bool covered = macros_.is_covered() || (kRemoteBuilt && remote_editor_ != nullptr);
    if (covered) show_toast(kUseTouch);
    return covered;
}

void SettingsScreen::turn_width(int clicks) {
    knob_used_ = true;
    if (question_ != nullptr) question_->turn(clicks);
    else if (needs_touch()) return;
    else if (rows_.marked() != SettingRows::kNoRow) mark_row(rows_.next(clicks));
    else mark_section(frame_.next(marked_, clicks));
}

void SettingsScreen::turn_shift(int clicks, int speed) {
    knob_used_ = true;
    if (question_ != nullptr) {
        question_->turn(clicks);
    } else if (!needs_touch() && rows_.marked() != SettingRows::kNoRow) {
        if (const Reason reason = rows_.turn(clicks, speed); reason != Reason::None) show_refusal(reason);
    }
}

void SettingsScreen::push_knob() {
    knob_used_ = true;
    if (question_ != nullptr) {
        question_->push();
        return;
    }
    if (needs_touch()) return;
    if (rows_.marked() != SettingRows::kNoRow) {
        rows_.push();
        if (question_ != nullptr) question_->push();  // Marks CANCEL
        return;
    }
    if (marked_ != section_) actions_.open(marked_);
    // The antennas, the macros and the radio unit have no rows for the knob
    const int first = section_ == Section::Remote ? SettingRows::kNoRow : rows_.next(1);
    if (first == SettingRows::kNoRow) show_toast(kUseTouch);
    else mark_row(first);
}

void SettingsScreen::hold_knob() {
    knob_used_ = true;
    if (question_ != nullptr) question_->cancel();
    else if (needs_touch()) return;
    else if (rows_.marked() != SettingRows::kNoRow) mark_row(SettingRows::kNoRow);
    else actions_.close();
}

}  // namespace ui

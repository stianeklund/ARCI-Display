#include "settings/settings_screen.h"

#include "remote_built.h"
#include "sound_built.h"
#include "settings/remote_editor.h"
#include "settings/section_audio.h"
#include "settings/section_cat.h"
#include "settings/section_cw.h"
#include "settings/section_display.h"
#include "settings/section_remote.h"
#include "settings/section_remote_levels.h"
#include "settings/section_waterfall.h"

namespace ui {
namespace {

constexpr uint32_t kToastMs = 1400;
// Without this, a turn over the menu would create each page and ask the radio for its values
constexpr uint32_t kKnobRestMs = 150;

constexpr char kUseTouch[] = "TOUCH ONLY";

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

PageSpec page_of(Section section, bool with_remote, bool usb_sound) {
    if constexpr (kRemoteBuilt) {
        if (with_remote && section == Section::Cw) return cw_client_page(usb_sound);
        if (with_remote && section == Section::Audio) return audio_client_page(usb_sound);
        if (with_remote && section == Section::Waterfall) return waterfall_page(true);
        if (with_remote && section == Section::Remote) return remote_page();
    }
    switch (section) {
        case Section::Display: return display_page();
        case Section::Audio: return audio_page();
        case Section::Cw: return cw_page();
        case Section::Cat: return cat_page();
        case Section::Waterfall:
            if constexpr (kSoundOfHost) return waterfall_page(false);  // No LISTEN key without the client
            break;
        case Section::Antennas:  // These two have pages of their own
        case Section::Macros:
        case Section::Remote: break;  // Above
    }
    return {};
}

SettingsScreen::~SettingsScreen() {
    if (toast_end_ != nullptr) lv_timer_delete(toast_end_);
    if (open_marked_ != nullptr) lv_timer_delete(open_marked_);
    macros_.close();
    if (screen_ != nullptr) lv_obj_delete(screen_);
}

lv_obj_t *SettingsScreen::create(const Actions &actions, SettingsMemory &memory, bool with_remote, bool usb_sound) {
    actions_ = actions;
    memory_ = &memory;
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
    columns_.close();
    antennas_.reset();
    macros_.close();
    remote_editor_.reset();
    toast_ = "";
    show_message({});
    section_ = marked_ = section;
    memory_->page = section;
    lv_timer_pause(open_marked_);
    frame_.show_section(section);
    if (section == Section::Antennas) {
        antennas_ = std::make_unique<AntennasPage>();
        antennas_->create(screen_, actions_.change);
    } else if (section == Section::Macros) {
        macros_.open(screen_, actions_.macros);
    } else {
        columns_.open(screen_, page_of(section, with_remote_, usb_sound_),
                      memory_->rows[static_cast<size_t>(section)], {on_row, this}, {on_chosen, this});
    }
}

void SettingsScreen::show(std::span<const RowValue> rows) {
    columns_.show(rows);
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

// By a finger or the knob. A finger takes the bar out of the menu
void SettingsScreen::on_row(void *context, int row, int value) {
    auto &screen = *static_cast<SettingsScreen *>(context);
    if (screen.knob_used_ && screen.columns_.is_open()) screen.mark_row(true);
    screen.actions_.change(row, value);
}

// By a finger or the knob. After the knob was used, the bar goes where the finger is
void SettingsScreen::on_chosen(void *context, int row) {
    auto &screen = *static_cast<SettingsScreen *>(context);
    screen.memory_->rows[static_cast<size_t>(screen.section_)] = static_cast<uint8_t>(row);
    if (screen.knob_used_) screen.mark_row(true);
}

// Or back to the menu
void SettingsScreen::mark_row(bool here) {
    marked_ = section_;
    lv_timer_pause(open_marked_);
    columns_.mark(here);
    frame_.show_knob(section_, !here);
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
    else if (columns_.marked()) columns_.step(clicks);
    else mark_section(frame_.next(marked_, clicks));
}

void SettingsScreen::turn_shift(int clicks, int speed) {
    knob_used_ = true;
    if (question_ != nullptr) {
        question_->turn(clicks);
    } else if (!needs_touch() && columns_.marked()) {
        if (columns_.touch_only()) {
            show_toast(kUseTouch);
        } else if (const Reason reason = columns_.turn(clicks, speed); reason != Reason::None) {
            show_refusal(reason);
        }
    }
}

void SettingsScreen::push_knob() {
    knob_used_ = true;
    if (question_ != nullptr) {
        question_->push();
        return;
    }
    if (needs_touch()) return;
    if (columns_.marked()) {
        if (columns_.touch_only()) {
            show_toast(kUseTouch);
            return;
        }
        columns_.push();
        if (question_ != nullptr) question_->push();  // Marks CANCEL
        return;
    }
    if (marked_ != section_) actions_.open(marked_);
    // The antennas and the macros have no columns for the knob
    if (columns_.is_open()) mark_row(true);
    else show_toast(kUseTouch);
}

void SettingsScreen::hold_knob() {
    knob_used_ = true;
    if (question_ != nullptr) question_->cancel();
    else if (needs_touch()) return;
    else if (columns_.marked()) mark_row(false);
    else actions_.close();
}

}  // namespace ui

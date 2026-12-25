// The settings: the menu, the open section, the macros, and the question before a restart.
// Plain data in, touches out. The owner deletes it, but not from one of its callbacks.
#pragma once

#include <memory>

#include "settings/macros_page.h"
#include "settings/question.h"
#include "settings/section_antennas.h"
#include "settings/setting_rows.h"
#include "settings/settings_frame.h"

namespace ui {

class SettingsScreen {
public:
    struct Actions {
        Callback<Section> open;  // A touch in the menu, also on the section that is open
        RowAction change;        // The numbers are those of the rows of the open section
        Action restart;          // The answer to ask_restart()
        Action close;
        MacrosActions macros;
    };

    SettingsScreen() = default;
    ~SettingsScreen();
    SettingsScreen(const SettingsScreen &) = delete;
    SettingsScreen &operator=(const SettingsScreen &) = delete;

    // It is not shown yet, and no section is open
    lv_obj_t *create(const Actions &actions);

    // Only the open section exists. It always starts from its front, and stays empty until show()
    void open(Section section);

    // For the open section. Equal data draws nothing
    void show(std::span<const RowValue> rows);
    void show(const AntennasValues &values);
    void show(const MacrosData &data);

    void show_mark(StateMark mark);
    void show_toast(const char *text);  // In place of the message, for a short time
    void show_refusal(Reason reason);
    void ask_restart();
    bool asks_restart() const { return question_ != nullptr; }  // Until CANCEL
    void close_questions();  // As with CANCEL

private:
    void show_message(const Message &message);
    void show_toast_or_message();

    lv_obj_t *screen_ = nullptr;
    Actions actions_;
    StateMark mark_ = StateMark::None;
    Message message_;        // Its texts are constants
    const char *toast_ = "";  // As above. Empty: none
    lv_timer_t *toast_end_ = nullptr;

    SettingsFrame frame_;
    SettingRows rows_;
    std::unique_ptr<AntennasPage> antennas_;
    MacrosPage macros_;
    std::unique_ptr<Question> question_;
};

}  // namespace ui

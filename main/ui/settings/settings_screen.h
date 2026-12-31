// The settings: the menu, the open page, the macros, the radio unit editor, and the question before a restart.
// Plain data in, touches out. The owner deletes it, but not from one of its callbacks.
#pragma once

#include <memory>

#include "settings/macros_page.h"
#include "settings/question.h"
#include "settings/remote_edit.h"
#include "settings/section_antennas.h"
#include "settings/setting_columns.h"
#include "settings/settings_frame.h"

namespace ui {

// Which page was open, and on each page which row was chosen. The owner keeps it as long as they are to be remembered
struct SettingsMemory {
    Section page = Section::Display;
    std::array<uint8_t, kSectionCount> rows = {};  // In the order of Section
};

// The rows of a page. with_remote: the build has the client of a radio unit, and only then there are the pages
// Waterfall and Remote, and rows of the display itself on others. usb_sound: with the USB sound card. Antennas and
// Macros have no rows here
PageSpec page_of(Section section, bool with_remote, bool usb_sound);

class SettingsScreen {
public:
    struct Actions {
        Callback<Section> open;  // A touch in the menu, also on the section that is open
        RowAction change;        // The numbers are those of the rows of the open section
        Action restart;          // The answer to ask_restart()
        Action close;
        MacrosActions macros;
        Callback<const RemoteDraft &> save_remote;  // SAVE in the radio unit editor, which stays open
    };

    SettingsScreen() = default;
    ~SettingsScreen();
    SettingsScreen(const SettingsScreen &) = delete;
    SettingsScreen &operator=(const SettingsScreen &) = delete;

    // It is not shown yet, and no section is open. memory must outlive the screen. with_remote: the menu has the page of the client of a radio unit.
    // usb_sound: that client is the PC's sound card too
    lv_obj_t *create(const Actions &actions, SettingsMemory &memory, bool with_remote = false, bool usb_sound = false);

    // Only the open page exists. Macros and antennas start from their front. It stays empty until show()
    void open(Section section);

    // For the open section. Equal data draws nothing
    void show(std::span<const RowValue> rows);
    void show(const AntennasValues &values);
    void show(const MacrosData &data);

    // Over the page of the radio unit. CANCEL closes it
    void edit_remote(const RemoteDraft &draft);

    void show_mark(StateMark mark);
    void show_toast(const char *text);  // In place of the message, for a short time
    void show_refusal(Reason reason);
    void ask_restart();
    bool asks_restart() const { return question_ != nullptr; }  // Until CANCEL
    void close_questions();  // As with CANCEL

    // The SHIFT/WIDTH knob of ARCI. An amber bar shows where it is: in the menu, in the columns or in the question.
    // WIDTH moves the bar. A push goes from the menu into the page, and holding the knob goes back, and then closes
    void turn_width(int clicks);
    void turn_shift(int clicks, int speed);  // Changes the chosen setting. speed: steps for each click of a long range
    void push_knob();
    void hold_knob();

private:
    static void on_row(void *screen, int row, int value);
    static void on_chosen(void *screen, int row);
    void mark_row(bool here);
    void mark_section(Section section);
    bool needs_touch();  // Tells it too
    void show_message(const Message &message);
    void show_toast_or_message();

    lv_obj_t *screen_ = nullptr;
    Actions actions_;
    SettingsMemory *memory_ = nullptr;
    bool with_remote_ = false;
    bool usb_sound_ = false;
    StateMark mark_ = StateMark::None;
    Message message_;        // Its texts are constants
    const char *toast_ = "";  // As above. Empty: none
    lv_timer_t *toast_end_ = nullptr;
    Section section_ = Section::Display;  // The open one
    Section marked_ = Section::Display;    // In the menu. It opens when the knob rests
    lv_timer_t *open_marked_ = nullptr;
    bool knob_used_ = false;

    SettingsFrame frame_;
    SettingColumns columns_;
    std::unique_ptr<AntennasPage> antennas_;
    MacrosPage macros_;
    std::unique_ptr<Question> question_;
    // The radio unit editor. Held as its base, so that a build without the client has nothing of it
    std::unique_ptr<CoverPage> remote_editor_;
};

}  // namespace ui

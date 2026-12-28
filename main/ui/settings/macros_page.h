// Settings > Macros. Shows what each F-key does, all macros, the editor, and the question before one is deleted.
// Nothing here runs a macro.
#pragma once

#include <memory>

#include "settings/macro_editor.h"
#include "settings/macro_keys.h"
#include "settings/macro_list.h"
#include "settings/macros_bar.h"
#include "settings/macros_data.h"
#include "settings/question.h"
#include "widgets/touch_pause.h"

namespace ui {

// The texts are only there during the call. The command is as it is typed: a ';' after each part
struct MacroTexts {
    uint8_t id;
    const char *name;
    const char *command;
};

// What the user wants. They may call show() at once
struct MacrosActions {
    Callback<const MacroTexts &> save;
    Callback<uint8_t, int> move;  // This macro to one place, away from all others. Place 0: on no F-key
    Callback<uint8_t> erase;
    Action refresh;               // Ask ARCI for all again
    Action refused;               // A change or REFRESH without the link to ARCI
};

class MacrosPage {
public:
    // Always starts with the F-keys. The screen must not be deleted before close()
    void open(lv_obj_t *screen, const MacrosActions &actions);
    void close();
    void close_question() { question_.reset(); }
    bool is_open() const { return screen_ != nullptr; }
    bool is_covered() const { return editor_ != nullptr || question_ != nullptr; }  // Something to finish first

    // The data is copied, but not the texts in it
    void show(const MacrosData &data);

    // The editor and the question cover the whole screen, and have their own mark and place for a short message
    void show_mark(StateMark mark);
    void show_message(const char *message);  // Empty: none

private:
    void change_view(MacrosView view, int place = 0);
    void refresh();
    void edit(const MacroDraft &draft);
    void close_editor();
    void ask_to_delete();
    void save();
    template <typename Page>
    void show_head(Page *page);

    static void on_bar(void *page, MacrosBar::Press press);
    static void on_place(void *page, int place);
    static void on_list(void *page, MacroList::Press press, int number);
    static void on_editor(void *page, MacroEditor::Press press);
    static void on_yes(void *page);
    static void on_no(void *page);

    lv_obj_t *screen_ = nullptr;
    MacrosActions actions_;
    MacrosData data_;
    MacrosView view_ = MacrosView::Keys;
    int place_ = 0;  // With MacrosView::Choose
    int page_ = 0;   // Of the list. 0: the one with the macro in use
    StateMark mark_ = StateMark::None;
    char message_[32] = {};
    TouchPause pause_;  // From when something else came under the finger. A new page of the list is wanted at once
    // Only what is seen exists, and the editor under the question
    std::unique_ptr<MacrosBar> bar_;
    std::unique_ptr<MacroKeys> keys_;
    std::unique_ptr<MacroList> list_;
    std::unique_ptr<MacroEditor> editor_;
    std::unique_ptr<Question> question_;
};

}  // namespace ui

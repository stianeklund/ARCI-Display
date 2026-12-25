// Name, commands and F-key of one macro. The one in use has the lower half of the screen: the keyboard or the places.
#pragma once

#include <memory>

#include "settings/cover_page.h"
#include "settings/macro_keyboard.h"
#include "settings/macro_places.h"
#include "settings/macros_data.h"
#include "settings/text_field.h"

namespace ui {

class MacroEditor final : public CoverPage {
public:
    enum class Press : uint8_t { Save, Cancel, Delete, Refused };

    // draft.id is 0 for a new macro. Save is only reported when nothing is missing
    void create(lv_obj_t *screen, const MacroDraft &draft, Callback<Press> action);
    // New answers of ARCI change what is around the draft, never the draft
    void show(const MacrosData &data);
    const MacroDraft &draft() const { return draft_; }
    // What the user changed. Something else can have changed on the PC, and stays
    bool has_new_texts() const { return is_new() || !same_texts(draft_, before_); }
    bool is_moved() const { return draft_.place != before_.place; }

private:
    void refresh();
    void use(MacroField field, int caret);
    void type(char letter);
    void erase();
    bool is_new() const { return draft_.id == 0; }

    template <Press kPress>
    static void on_key(void *editor) { static_cast<MacroEditor *>(editor)->press(kPress); }
    template <MacroField kField>
    static void on_field(void *editor, int caret) { static_cast<MacroEditor *>(editor)->use(kField, caret); }
    static void on_place_box(void *editor) { static_cast<MacroEditor *>(editor)->use(MacroField::Place, 0); }
    static void on_place(void *editor, int place);
    static void on_keyboard(void *editor, MacroKeyboard::Press press, char letter);
    void press(Press press);

    MacroDraft draft_, before_;
    int caret_ = 0;
    const MacrosData *data_ = nullptr;
    Callback<Press> action_;
    Key delete_, cancel_, save_;
    TextField name_, command_;
    MacroPlaceBox place_;
    std::unique_ptr<MacroKeyboard> keyboard_;  // One of these two exists
    std::unique_ptr<MacroPlaces> places_;
};

}  // namespace ui

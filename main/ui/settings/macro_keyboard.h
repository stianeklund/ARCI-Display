// The keyboard of the macro editor: one part for all letters, and three keys that repeat while they are held.
#pragma once

#include "widgets/key.h"

namespace ui {

class MacroKeyboard final : public Part {
public:
    enum class Press : uint8_t { Letter, Delete, Left, Right };
    using Action = Callback<Press, char>;  // The character comes with Press::Letter

    static constexpr int kLetterCount = 43;
    static Rect letter_area(int index);  // Where a letter is touched

    void create(lv_obj_t *parent, Action action);
    void show_semicolon(bool possible);  // A name cannot have one

private:
    void draw(Painter &painter) const override;
    static void on_touch(lv_event_t *event);
    template <Press kPress>
    static void on_key(void *keyboard) { static_cast<MacroKeyboard *>(keyboard)->action_(kPress, 0); }

    Action action_;
    bool semicolon_ = true;
    Key delete_, left_, right_;
};

}  // namespace ui

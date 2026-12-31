// SPLIT, RIT and XIT beside the second frequency, for when the bottom line has no room for them. The offset stands after
// the word it belongs to.
#pragma once

#include <array>

#include "main_screen/lamp_word.h"
#include "main_screen/layout.h"
#include "main_screen/radio_state.h"
#include "main_screen/shift_values.h"

namespace ui {

class ShiftWords final : public Part {
public:
    // touch_above: how much of the height of the touch areas is above y
    void create(lv_obj_t *parent, float y, float right, Callback<BottomKey> on_press,
                float touch_above = main_layout::kWordsTouchHeight / 2);
    void show(const ShiftValues &values, RadioState radio, bool touch);  // Not for a radio that is off

private:
    struct Offset {
        char text[12] = "";
        float x = 0;
        TextSize size = TextSize::k24;
    };

    void show_offset(Offset &shown, const char *text, float x, float room);
    void draw(Painter &painter) const override;

    float y_ = 0;
    float split_end_ = 0, rit_end_ = 0, xit_end_ = 0;
    LampWord split_, rit_, xit_;
    Offset split_offset_, offset_;
    lv_color_t offset_color_ = color::kValue;
};

}  // namespace ui

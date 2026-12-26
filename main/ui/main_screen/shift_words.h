// SPLIT, RIT and XIT beside the second frequency, for when the bottom line has no room for them. The offset stands after
// the word it belongs to.
#pragma once

#include <array>

#include "main_screen/lamp_word.h"
#include "main_screen/radio_state.h"
#include "main_screen/shift_values.h"

namespace ui {

class ShiftWords final : public Part {
public:
    void create(lv_obj_t *parent, float y, float right, Callback<BottomKey> on_press);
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
    LampWord split_, rit_, xit_;
    Offset split_offset_, offset_;
    lv_color_t offset_color_ = color::kValue;
};

}  // namespace ui

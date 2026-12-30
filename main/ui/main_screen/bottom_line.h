// The settings below the frequency on one line: the mode, the band, AGC and the antenna in use. It stands above the
// F-keys with two lines of names, and below the received sound, the small one only with a slim deck. Where SPLIT, RIT,
// XIT and their offset have no place in the field, it has them too.
#pragma once

#include "main_screen/bottom_values.h"
#include "main_screen/lamp_word.h"
#include "main_screen/line_field.h"

namespace ui {

class BottomLine : public Part {
public:
    // top: of the line. Without shifts SPLIT, RIT and XIT stand in the field
    void create(lv_obj_t *parent, float top, bool shifts, Callback<BottomKey> on_press);
    void show(const BottomValues &values);

private:
    void show_shifts(const BottomValues &values, const BottomLooks &looks);
    void show_antenna(const char *name, lv_color_t color);
    void draw(Painter &painter) const override;

    float top_ = 0;
    bool shifts_ = false;
    LineField mode_, band_, agc_, antenna_key_;
    LampWord split_, rit_, xit_;
    // The antenna when it is only shown: at its left beside the shifts, else at the right end
    float antenna_x_ = 0, longest_antenna_ = 0;
    char antenna_[64] = "";
    lv_color_t antenna_color_ = color::kIdle;
    char offset_[12] = "";  // Of RIT and XIT
    lv_color_t offset_color_ = color::kValue;
};

}  // namespace ui

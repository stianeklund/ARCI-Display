// The settings below the frequency on one line, above the F-keys with two lines each: the mode, DATA, the band, AGC and
// the antenna in use.
#pragma once

#include "main_screen/bottom_values.h"
#include "main_screen/lamp_word.h"
#include "main_screen/line_field.h"

namespace ui {

class BottomLine : public Part {
public:
    void create(lv_obj_t *parent, Callback<BottomKey> on_press);
    void show(const BottomValues &values);  // SPLIT, RIT and XIT stand in the field

private:
    void show_antenna(const char *name, lv_color_t color);
    void draw(Painter &painter) const override;

    LineField mode_, band_, agc_, antenna_key_;
    LampWord data_;
    char antenna_[64] = "";  // When it is only shown
    lv_color_t antenna_color_ = color::kIdle;
};

}  // namespace ui

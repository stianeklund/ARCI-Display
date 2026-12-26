// The settings below the frequency in columns, each with its name above it: MODE, DATA, BAND, AGC, the antenna in use,
// SPLIT, RIT and XIT.
#pragma once

#include "main_screen/bottom_field.h"
#include "main_screen/bottom_values.h"

namespace ui {

class BottomRow : public Part {
public:
    // With the names of the F-keys below it, or alone and lower
    void create(lv_obj_t *parent, bool above_key_names, Callback<BottomKey> on_press);
    void show(const BottomValues &values);

private:
    void draw(Painter &) const override {}

    BottomField mode_, data_, band_, agc_, split_, rit_, xit_;
    BottomField antenna_, antenna_key_;  // One of them is there
    bool link_ = true;
};

}  // namespace ui

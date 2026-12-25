// The mark in the top panel that says what the radio does: RX, TX or LINK LOST.
#pragma once

#include "main_screen/radio_state.h"
#include "widgets/part.h"

namespace ui {

class RadioMark final : public Part {
public:
    void create(lv_obj_t *parent, float x);
    void set(RadioState state);  // Not for a radio that is off

private:
    void draw(Painter &painter) const override;

    Rect box(RadioState state) const;

    float x_ = 0;
    RadioState state_ = RadioState::Receive;
};

}  // namespace ui

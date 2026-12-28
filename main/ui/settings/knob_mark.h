// The amber bar that shows where the SHIFT/WIDTH knob of ARCI is.
#pragma once

#include "widgets/part.h"

namespace ui {

inline constexpr float kKnobMarkWidth = 5;  // Also of the bar in the menu

// The next one of a number of places, past the end to the start and back
constexpr int wrapped(int place, int count) { return (place % count + count) % count; }

class KnobMark final : public Part {
public:
    // All places it can have are inside this area
    void create(lv_obj_t *parent, const Rect &area) { create_part(parent, area); }

    void show(const Rect &bar) {
        redraw(bar_);
        bar_ = bar;
        redraw(bar_);
    }
    void hide() { show({}); }

private:
    void draw(Painter &painter) const override {
        if (bar_.w > 0) painter.rect(bar_, color::kOn);
    }

    Rect bar_ = {};
};

}  // namespace ui

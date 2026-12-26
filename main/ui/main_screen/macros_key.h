// The word F-KEYS on the first line of the top panel. Touching it opens the strip that runs the macros of F1 to F6.
#pragma once

#include "widgets/part.h"

namespace ui {

class MacrosKey final : public Part {
public:
    void create(lv_obj_t *parent, float right_x);  // Where its triangle ends
    void show(bool opens, bool touch);             // opens: with the triangle

private:
    void draw(Painter &painter) const override;

    float x_ = 0;
    bool opens_ = false;
    ShapeMask triangle_;
};

}  // namespace ui

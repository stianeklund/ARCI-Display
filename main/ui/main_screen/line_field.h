// One setting of the bottom line: a name, its value after it, and a triangle. It opens a strip.
#pragma once

#include "main_screen/bottom_values.h"
#include "theme/shape_mask.h"
#include "widgets/part.h"

namespace ui {

class LineField final : public Part {
public:
    // name must stay valid, and may be empty. A long value is cut
    void create(lv_obj_t *parent, const char *name, float x, float width, BottomKey key, Callback<BottomKey> on_press);
    void show(const char *value, const BottomLook &look);

private:
    void draw(Painter &painter) const override;

    const char *name_ = "";
    float x_ = 0, value_x_ = 0;
    float longest_value_ = 0;
    char value_[64] = "";
    float value_width_ = 0;
    BottomLook look_ = {};
    ShapeMask triangle_;
    BottomKey key_ = BottomKey::Mode;
    Callback<BottomKey> on_press_;
};

}  // namespace ui

// One setting of the bottom line: a name, its value after it, and a triangle. It opens a strip.
#pragma once

#include "main_screen/bottom_values.h"
#include "theme/shape_mask.h"
#include "widgets/part.h"

namespace ui {

class LineField final : public Part {
public:
    struct Place {
        float x, top, width;  // top: of the line
        bool name_gives_way = false;  // A value that does not fit beside the name takes its place
    };

    // name must stay valid, and may be empty. A long value is cut
    void create(lv_obj_t *parent, const char *name, const Place &place, BottomKey key, Callback<BottomKey> on_press);
    void show(const char *value, const BottomLook &look, const Suffix &suffix = {});

private:
    void draw(Painter &painter) const override;

    const char *name_ = "";
    Place place_ = {};
    float name_room_ = 0;  // What the name and the gap after it take
    float value_x_ = 0;
    char value_[64] = "";  // Without its suffix
    float head_width_ = 0, value_width_ = 0;  // Without and with the suffix
    Suffix suffix_;
    BottomLook look_ = {};
    ShapeMask triangle_;
    BottomKey key_ = BottomKey::Mode;
    Callback<BottomKey> on_press_;
};

}  // namespace ui

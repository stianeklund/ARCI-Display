// One field of the bottom row: a name with its value below. It opens a strip (triangle), is a lamp (bar), or neither.
#pragma once

#include "main_screen/bottom_values.h"
#include "theme/shape_mask.h"
#include "widgets/part.h"

namespace ui {

class BottomField : public Part {
public:
    struct Lines {
        float top;          // Of the panel, where the bar is
        float name, value;  // Below it
        float end;
    };

    // lines and name must stay valid. The antenna has two columns, and there a long value is cut.
    // shift moves the texts sideways in their column, but not the touch area
    void create_key(lv_obj_t *parent, const Lines &lines, const char *name, int column, BottomKey key,
                    Callback<BottomKey> on_press, float shift = 0);
    // Cannot be touched. Two columns too
    void create_text(lv_obj_t *parent, const Lines &lines, const char *name, int column, float shift);

    void show(const char *value, const BottomLook &look, const Suffix &suffix = {});

private:
    void create(lv_obj_t *parent, const Lines &lines, const char *name, int column, int columns, bool triangle,
                float shift);
    void draw(Painter &painter) const override;

    float name_y() const { return lines_->top + lines_->name; }
    float value_y() const { return lines_->top + lines_->value; }

    const Lines *lines_ = nullptr;
    float x_ = 0, width_ = 0;
    float centre_ = 0;  // Of the texts
    float longest_value_ = 0;
    const char *name_ = "";
    float name_x_ = 0;
    char value_[64] = "";  // Without its suffix
    float head_width_ = 0, value_width_ = 0;  // Without and with the suffix
    Suffix suffix_;
    TextSize value_size_ = TextSize::k28;
    BottomLook look_ = {};
    ShapeMask triangle_;
    BottomKey key_ = BottomKey::Mode;
    Callback<BottomKey> on_press_;
};

}  // namespace ui

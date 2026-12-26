// One field of the bottom row: a name with its value below. It opens a strip (triangle), is a lamp (bar), or neither.
#pragma once

#include <cstdint>

#include "theme/shape_mask.h"
#include "widgets/part.h"

namespace ui {

enum class BottomKey : uint8_t { Mode, Data, Band, Agc, Split, Rit, Xit, Antenna };

class BottomField : public Part {
public:
    enum class Bar : uint8_t { None, Unlit, Lit };
    struct Look {
        lv_color_t name_color;
        lv_color_t value_color;
        Bar bar = Bar::None;
        bool triangle = false;
        bool touch = false;
    };

    // name must stay valid. The antenna has two columns, and there a long value is cut
    void create_key(lv_obj_t *parent, const char *name, int column, BottomKey key, Callback<BottomKey> on_press);
    // Cannot be touched. Two columns too
    void create_text(lv_obj_t *parent, const char *name, int column);

    void show(const char *value, const Look &look);

private:
    void create(lv_obj_t *parent, const char *name, int column, int columns, bool triangle);
    void draw(Painter &painter) const override;

    float x_ = 0, width_ = 0;
    float longest_value_ = 0;
    const char *name_ = "";
    float name_x_ = 0;
    char value_[64] = "";
    float value_width_ = 0;
    Look look_ = {};
    ShapeMask triangle_;
    BottomKey key_ = BottomKey::Mode;
    Callback<BottomKey> on_press_;
};

}  // namespace ui

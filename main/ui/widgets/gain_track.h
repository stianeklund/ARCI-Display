// A setting, not a measurement: a thin line with a marker at the value. Offsets are filled from the middle.
#pragma once

#include "widgets/part.h"

namespace ui {

class GainTrack final : public Part {
public:
    struct Look {
        float thickness;
        float marker_height;
        float marker_width;
        lv_color_t marker;
    };
    enum class Origin : uint8_t { Left, Middle };

    // y is the centre of the line. The marker reaches half its width outside both ends
    void create(lv_obj_t *parent, float x, float y, float width, const Look &look);
    void move_to(float x, float width);
    void set(float fraction, Origin origin = Origin::Left);

private:
    void draw(Painter &painter) const override;
    Rect area() const;
    Rect marker() const;

    float x_ = 0, y_ = 0, width_ = 0;
    Look look_ = {};
    float fraction_ = 0;
    Origin origin_ = Origin::Left;
};

}  // namespace ui

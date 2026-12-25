// The body of the receive filter: a bar with sloping ends, filled or only its outline.
#pragma once

#include "theme/painter.h"

namespace ui {

class FilterShape {
public:
    // The slopes start at the bottom of the area, at its left and right side. They do not cross
    void set(const Rect &area, float slope, bool solid);
    void draw(Painter &painter, lv_color_t color) const;

private:
    void make_filled();
    void make_outline();

    Rect area_ = {};
    float slope_ = 0;
    bool solid_ = true;
    ShapeMask left_, right_;   // Only the slopes are pictures
    ShapeMask top_, bottom_;   // Between them: the line of the outline, or rows of pixels that are filled only in part
};

}  // namespace ui

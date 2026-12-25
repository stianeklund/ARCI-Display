// The gear on the first line of the top panel. Touching it opens the settings.
#pragma once

#include "widgets/part.h"

namespace ui {

class GearKey final : public Part {
public:
    void create(lv_obj_t *parent, float x, float size);
    void set_place(float x, float size);  // x is the left side of the gear

private:
    void draw(Painter &painter) const override;

    float x_ = 0;
    ShapeMask gear_;
};

}  // namespace ui

// The gear in the top right corner. Touching it opens the settings.
#pragma once

#include "widgets/part.h"

namespace ui {

class GearKey final : public Part {
public:
    void create(lv_obj_t *parent);

private:
    void draw(Painter &painter) const override;

    ShapeMask gear_;
};

}  // namespace ui

// The figures above or below a meter.
#pragma once

#include <array>
#include <cstddef>

#include "widgets/part.h"

namespace ui {

class MeterScale final : public Part {
public:
    struct Mark {
        float at;          // Fraction of the bar
        const char *text;  // nullptr is the infinity sign
    };
    static constexpr size_t kMaxMarks = 8;

    // Figures without room beside the previous one are left out. Those above the fraction hot_from are red
    void create(lv_obj_t *parent, const Mark *marks, size_t count, float x, float y, float width, float hot_from);
    void set_dimmed(bool dimmed);

private:
    struct Figure {
        const char *text;
        float x;  // Centre
        bool hot;
    };
    void draw(Painter &painter) const override;

    std::array<Figure, kMaxMarks> figures_ = {};
    size_t count_ = 0;
    ShapeMask infinity_;
    float y_ = 0;
    bool dimmed_ = false;
};

}  // namespace ui

// The figures above or below a meter.
#pragma once

#include <array>
#include <cstddef>

#include "widgets/segment_meter.h"

namespace ui {

class MeterScale final : public Part {
public:
    struct Mark {
        float at;          // Fraction of the bar
        const char *text;  // nullptr is the infinity sign
    };
    static constexpr size_t kMaxMarks = 9;

    // The figure at an end of the bar starts or ends with it. Figures above the fraction hot_from are red
    void create(lv_obj_t *parent, const Mark *marks, size_t count, float x, float y, float width, float hot_from);
    void set(MeterUse use);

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
    MeterUse use_ = MeterUse::Measuring;
};

}  // namespace ui

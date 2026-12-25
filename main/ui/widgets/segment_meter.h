// A measured value: a name and a bar of segments, with a peak segment and a red part at the end.
#pragma once

#include <array>

#include "widgets/part.h"

namespace ui {

class SegmentMeter final : public Part {
public:
    struct Values {
        float fraction = 0;  // 0 to 1 of the bar
        float peak = 0;      // 0 shows no peak
        bool dimmed = false;
        bool warning = false;  // Red name
    };

    // The bar takes what name_width leaves of the row. Segments from the fraction hot_from are red
    void create(lv_obj_t *parent, const char *name, const Rect &row, float name_width, float hot_from);
    void set(const Values &values);

private:
    struct Lit {
        int count = 0;
        int peak = -1;  // Index of the peak segment
        bool on(int segment) const { return segment < count || segment == peak; }
    };
    struct Segment {
        int16_t left, right;  // Pixels
    };
    static constexpr int kMaxSegments = 52;

    void draw(Painter &painter) const override;
    lv_area_t area_px(int first, int last) const;

    const char *name_ = "";
    Rect row_ = {}, name_area_ = {};
    std::array<Segment, kMaxSegments> positions_ = {};
    int segments_ = 0, hot_ = 0;
    Lit lit_;
    bool dimmed_ = false, warning_ = false;
};

}  // namespace ui

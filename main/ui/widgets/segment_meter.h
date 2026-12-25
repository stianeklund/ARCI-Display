// A measured value: a name and a bar of segments, with a peak segment and a red part at the end.
// The radio reports every meter as 0 to 30 dots, and a segment stands for one or more whole dots.
#pragma once

#include "widgets/part.h"

namespace ui {

enum class MeterUse : uint8_t { Measuring, Resting, NoLink };
lv_color_t meter_text_color(MeterUse use);

class SegmentMeter final : public Part {
public:
    static constexpr int kDots = 30;

    struct Values {
        float fraction = 0;  // 0 to 1 of the bar
        float peak = 0;      // 0 shows no peak
        MeterUse use = MeterUse::Measuring;
        bool warning = false;  // Red name
    };

    struct Name {
        const char *text = "";
        float width = 0;
        TextSize size = TextSize::k18;
    };

    // The bar takes what the name leaves of the row: a whole number of pixels for each segment.
    // Segments that begin above last_blue_dot are red
    void create(lv_obj_t *parent, const Name &name, const Rect &row, int segments, int last_blue_dot);
    void set(const Values &values);

private:
    struct Lit {
        int count = 0;
        int peak = -1;  // Index of the peak segment
        bool on(int segment) const { return segment < count || segment == peak; }
    };

    void draw(Painter &painter) const override;
    int lit_segments(float fraction) const;
    int left_px(int segment) const;
    lv_area_t area_px(int first, int last) const;

    Name name_;
    Rect row_ = {}, name_area_ = {};
    int bar_px_ = 0, pitch_px_ = 0;
    int segments_ = kDots, first_red_ = kDots;
    Lit lit_;
    MeterUse use_ = MeterUse::Measuring;
    bool warning_ = false;
};

}  // namespace ui

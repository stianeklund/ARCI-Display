// The receive filter as a small picture: its slopes on a base line, the notch, and both edges in figures.
#pragma once

#include <array>

#include "widgets/part.h"

namespace ui {

class FilterGraph final : public Part {
public:
    struct Values {
        int low_hz = 0, high_hz = -1;  // The low edge may be below 0. High below low: not known, only the base line
        int full_scale_hz = 3600;     // At the right end of the base line
        int notch_hz = 0;             // 0 is no notch
        bool notch_wide = false;
        bool notch_marked = false;  // Amber line in the notch, while it is being turned
        bool dimmed = false;        // It has no effect now
        bool solid = true;          // Filled, or only the outline
        int radio_low_hz = 0, radio_high_hz = -1;  // A wider filter behind, as a thin line above. High below low: none
        bool operator==(const Values &) const = default;
    };

    static constexpr float kFigureY = kWide ? 40 / 3.0f : 13;  // Centre of the figures below the shape

    // The area of the shape. The base line and the figures come below it
    void create(lv_obj_t *parent, const Rect &shape);
    void set(const Values &values);

private:
    struct Figure {
        std::array<char, 12> text = {};
        float x = 0;  // Centre
        bool operator==(const Figure &) const = default;
    };
    struct Geometry {
        float left = 0, right = 0, slope = 0;  // The slopes start at left and right
        float notch = 0, notch_width = 0;      // No notch when the width is 0
        Figure low, high;
    };

    void draw(Painter &painter) const override;
    void draw_shape(Painter &painter) const;
    void draw_outline(Painter &painter) const;
    Geometry measure(const Values &values) const;
    void make_filled();
    void make_outline();
    void make_notch();
    void redraw_edge(float old_foot, float old_top, float foot, float top);
    void redraw_notch(const Geometry &geometry);
    void redraw_figure(const Figure &figure);

    Rect shape_ = {};
    Values values_;
    Geometry geometry_;
    ShapeMask left_, right_, notch_;
    ShapeMask top_;  // The line between the slopes of the outline
};

}  // namespace ui

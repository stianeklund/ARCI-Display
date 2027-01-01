// The receive filter as a small picture: a curve with soft flanks on a base line, the notch, and both edges in figures.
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
        bool solid = true;          // Filled, or a line along the curve with a dark fill
        int radio_low_hz = 0, radio_high_hz = -1;  // A wider filter behind, as a thin line above. High below low: none
        bool operator==(const Values &) const = default;
    };

    static constexpr float kFigureRise = 13;  // Center of the figures above the top of the shape
    static constexpr float kBaseLine = 1.5f;  // Its height, inside the shape at the foot

    // The area of the curve and its base line. The figures come above it
    void create(lv_obj_t *parent, const Rect &shape);
    void set(const Values &values);

private:
    struct Figure {
        std::array<char, 12> text = {};
        float x = 0;  // Center
        bool operator==(const Figure &) const = default;
    };
    struct Geometry {
        float left = 0, right = 0, flank = 0;  // The middles of the flanks, and how far each reaches across
        bool joined = false;                   // The flanks are one picture
        float notch = 0, notch_half = 0;       // Half its width at the top. No notch when it is 0
        Figure low, high;
    };

    void draw(Painter &painter) const override;
    void draw_shape(Painter &painter) const;
    void draw_line(Painter &painter) const;
    void draw_bracket(Painter &painter) const;
    Geometry measure(const Values &values) const;
    float level(float x) const;
    float cut(float x) const;
    float y_at(float height) const;  // On the screen, of a height of the curve
    void make_fill();
    void make_under(ShapeMask &mask, float from, float to, int steps);
    void make_notch();
    void make_line();
    void redraw_edge(float old_middle, float old_flank, float middle, float flank);
    void redraw_notch(const Geometry &geometry);
    void redraw_figure(const Figure &figure);

    Rect shape_ = {};
    Values values_;
    Geometry geometry_;
    ShapeMask left_, right_, notch_;  // The fill under the flanks, and what the notch takes away
    std::array<ShapeMask, 3> line_;   // The line of the outline where it is not level, from left to right
};

}  // namespace ui

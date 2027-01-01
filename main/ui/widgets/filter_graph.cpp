#include "widgets/filter_graph.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace {
constexpr TextSize kFigureSize = TextSize::k20;
constexpr float kFigureHeight = 18;
constexpr float kFigureGap = 10;
constexpr float kFlankShare = 0.7f;  // How far a flank reaches across, in heights of the shape
constexpr float kLeastWidth = 5;     // A narrower filter is drawn this wide, so that it is seen
constexpr float kLineWidth = 2;      // Of the outline
constexpr int kFlankSteps = 16;      // Straight pieces that make a flank
constexpr int kNotchSteps = 16;
constexpr float kLineStep = 0.5f;
constexpr float kNotchReach = 1.5f;      // Half the width of the notch at the top, in notch widths
constexpr float kNotchShare = 1 / 3.0f;  // The most of the filter it may take, so that both sides of a narrow one stay
constexpr float kNotchMarkRise = 3;  // The amber line starts this much above the shape
constexpr float kSideRoom = 16;      // For a notch or a flank at one of the ends
constexpr float kPi = 3.14159265f;
constexpr TextStyle kFigureStyle = {.size = kFigureSize, .color = color::kIdle, .align = Align::Center};

// Equal edges are possible: the radio lets the two cuts meet
constexpr bool known(const FilterGraph::Values &v) { return v.high_hz >= v.low_hz; }

// A soft step from 0 to 1, half a cosine wave
float soft_step(float t) { return 0.5f - 0.5f * std::cos(kPi * std::clamp(t, 0.0f, 1.0f)); }
}  // namespace

void FilterGraph::create(lv_obj_t *parent, const Rect &shape) {
    shape_ = shape;
    const float top = shape.y - kFigureRise - kFigureHeight / 2;
    create_part(parent, {shape.x - kSideRoom, top, shape.w + 2 * kSideRoom, shape.y + shape.h - top});
}

FilterGraph::Geometry FilterGraph::measure(const Values &v) const {
    Geometry g;
    if (!known(v)) return g;

    const float scale = static_cast<float>(v.full_scale_hz);
    const auto at = [&](int hz) { return shape_.x + std::clamp(hz / scale, 0.0f, 1.0f) * shape_.w; };
    g.left = at(v.low_hz);
    g.right = at(v.high_hz);
    if (g.right - g.left < kLeastWidth) {
        const float middle = (g.left + g.right) / 2;
        g.left = middle - kLeastWidth / 2;
        g.right = middle + kLeastWidth / 2;
    }
    g.flank = std::min(shape_.h * kFlankShare, g.right - g.left);  // The flanks of a narrow one just meet
    g.joined = g.right - g.left - g.flank < 2;                       // Apart they would share pixels

    const float notch = at(v.notch_hz), width = (v.notch_wide ? 1.7f : 1.0f) * std::max(5.0f, shape_.w * 0.018f);
    if (v.notch_hz > 0 && notch > g.left - width && notch < g.right + width) {
        g.notch = notch;
        g.notch_half = std::clamp((g.right - g.left) * kNotchShare / 2, 0.5f, width * kNotchReach);
    }

    std::snprintf(g.low.text.data(), g.low.text.size(), "%d", std::max(0, v.low_hz));
    std::snprintf(g.high.text.data(), g.high.text.size(), "%d", v.high_hz);
    const float low = text_width(g.low.text.data(), kFigureSize) / 2, high = text_width(g.high.text.data(), kFigureSize) / 2;
    g.low.x = std::max(shape_.x + low, g.left + low * 0.4f);
    g.high.x = std::min(shape_.x + shape_.w - high, g.right - high * 0.4f);
    const float missing = (low + high + kFigureGap - (g.high.x - g.low.x)) / 2;
    if (missing > 0) {
        g.low.x -= missing;
        g.high.x += missing;
        // A narrow filter near an end: both figures move back inside
        const float inside = std::max(0.0f, shape_.x + low - g.low.x) - std::max(0.0f, g.high.x + high - shape_.x - shape_.w);
        g.low.x += inside;
        g.high.x += inside;
    }
    return g;
}

void FilterGraph::set(const Values &values) {
    if (values == values_) return;
    const Values old_values = values_;
    const Geometry old = geometry_;
    values_ = values;
    geometry_ = measure(values);
    const Geometry &now = geometry_;

    const bool style = values.solid != old_values.solid;
    const bool flanks_changed = now.flank != old.flank || now.joined != old.joined;
    const bool left_moved = now.left != old.left || flanks_changed;
    const bool right_moved = now.right != old.right || flanks_changed;
    const bool notch_moved = now.notch != old.notch || now.notch_half != old.notch_half;
    if (left_moved || right_moved || style) make_fill();
    if (notch_moved || style) make_notch();
    if (left_moved || right_moved || notch_moved || style) make_line();

    if (style || known(values) != known(old_values) || values.full_scale_hz != old_values.full_scale_hz ||
        values.radio_low_hz != old_values.radio_low_hz || values.radio_high_hz != old_values.radio_high_hz) {
        redraw();
        return;
    }
    // Only the color of the shape. A transmission starts with this, together with most of the screen
    if (values.dimmed != old_values.dimmed) {
        redraw_edge(now.left, now.flank, now.left, now.flank);
        redraw_edge(now.left, now.flank, now.right, now.flank);
    }
    if (left_moved) redraw_edge(old.left, old.flank, now.left, now.flank);
    if (right_moved) redraw_edge(old.right, old.flank, now.right, now.flank);
    if (notch_moved || values.notch_marked != old_values.notch_marked) {
        redraw_notch(old);
        redraw_notch(now);
    }
    if (now.low != old.low) {
        redraw_figure(old.low);
        redraw_figure(now.low);
    }
    if (now.high != old.high) {
        redraw_figure(old.high);
        redraw_figure(now.high);
    }
}

void FilterGraph::redraw_edge(float old_middle, float old_flank, float middle, float flank) {
    const float left = std::min(old_middle - old_flank / 2, middle - flank / 2) - 2;
    const float right = std::max(old_middle + old_flank / 2, middle + flank / 2) + 2;
    redraw({left, shape_.y - 1, right - left, shape_.h + 1});
}

void FilterGraph::redraw_notch(const Geometry &g) {
    if (g.notch_half == 0) return;
    const float half = g.notch_half + 2;
    redraw({g.notch - half, shape_.y - kNotchMarkRise, 2 * half, shape_.h + kNotchMarkRise});
}

void FilterGraph::redraw_figure(const Figure &figure) {
    const float width = text_width(figure.text.data(), kFigureSize) + 2;
    redraw({figure.x - width / 2, shape_.y - kFigureRise - kFigureHeight / 2, width, kFigureHeight});
}

// The height of the filter curve at x, 0 at its foot and 1 at its top. The middle of a flank is at its edge
float FilterGraph::level(float x) const {
    const Geometry &g = geometry_;
    return std::min(soft_step((x - g.left) / g.flank + 0.5f), soft_step((g.right - x) / g.flank + 0.5f));
}

// The height the notch leaves at x: 0 in its middle, 1 beside it
float FilterGraph::cut(float x) const {
    const Geometry &g = geometry_;
    return g.notch_half > 0 ? soft_step(std::abs(x - g.notch) / g.notch_half) : 1;
}

// On the screen. The outline keeps half its line inside the shape
float FilterGraph::y_at(float height) const {
    const float inset = values_.solid ? 0 : kLineWidth / 2;
    return shape_.y + shape_.h - inset - height * (shape_.h - 2 * inset);
}

// Only the flanks are pictures. What is between them is a rectangle
void FilterGraph::make_fill() {
    left_.reset({});
    right_.reset({});
    if (!known(values_)) return;
    const Geometry &g = geometry_;
    const float start = g.left - g.flank / 2, end = g.right + g.flank / 2;
    const float top_from = g.left + g.flank / 2, top_to = g.right - g.flank / 2;
    if (g.joined) {
        make_under(left_, start, end, 2 * kFlankSteps);
    } else {
        make_under(left_, start, top_from, kFlankSteps);
        make_under(right_, top_to, end, kFlankSteps);
    }
}

// All under the curve from one x to another, down to the bottom of the shape. It goes on past both, as the mask cuts it
void FilterGraph::make_under(ShapeMask &mask, float from, float to, int steps) {
    std::array<Point, 2 * kFlankSteps + 5> corners;
    size_t count = 0;
    const float bottom = shape_.y + shape_.h;
    corners[count++] = {from - 1, bottom};
    corners[count++] = {from - 1, y_at(level(from))};
    for (int i = 0; i <= steps; i++) {
        const float x = from + (to - from) * i / steps;
        corners[count++] = {x, y_at(level(x))};
    }
    corners[count++] = {to + 1, y_at(level(to))};
    corners[count++] = {to + 1, bottom};
    mask.reset({from, shape_.y, to - from, shape_.h});
    mask.add_polygon(corners.data(), count);
}

// All above the curve of the notch. Taken from the fill, that leaves the lower of the two curves
void FilterGraph::make_notch() {
    notch_.reset({});
    const Geometry &g = geometry_;
    if (g.notch_half == 0) return;
    std::array<Point, kNotchSteps + 3> corners;
    const float from = g.notch - g.notch_half, y = shape_.y - 1;
    size_t count = 0;
    corners[count++] = {from, y};
    corners[count++] = {g.notch + g.notch_half, y};
    for (int i = kNotchSteps; i >= 0; i--) {
        const float x = from + 2 * g.notch_half * i / kNotchSteps;
        corners[count++] = {x, y_at(cut(x))};
    }
    notch_.reset({from, y, 2 * g.notch_half, shape_.y + shape_.h - y});
    notch_.add_polygon(corners.data(), count);
}

// The flanks and the notch. Those that meet become one picture. Between the pictures the line is a rectangle
void FilterGraph::make_line() {
    for (ShapeMask &line : line_) line.reset({});
    if (values_.solid || !known(values_)) return;
    const Geometry &g = geometry_;
    const float start = g.left - g.flank / 2, end = g.right + g.flank / 2;
    struct Columns {
        int from, to;  // Pixels, to not included
    };
    std::array<Columns, 3> columns;
    size_t count = 0;
    const auto add = [&](float from, float to) {
        from = std::max(from, start);
        to = std::min(to, end);
        if (from >= to) return;
        const Columns next = {floor_px(from * kScale), ceil_px(to * kScale)};
        size_t at = count++;  // They stay in order from left to right
        for (; at > 0 && columns[at - 1].from > next.from; at--) columns[at] = columns[at - 1];
        columns[at] = next;
    };
    add(start, start + g.flank);
    add(end - g.flank, end);
    if (g.notch_half > 0) add(g.notch - g.notch_half, g.notch + g.notch_half);

    size_t used = 0;
    for (size_t i = 0; i < count;) {
        Columns piece = columns[i++];
        while (i < count && columns[i].from <= piece.to) piece.to = std::max(piece.to, columns[i++].to);
        ShapeMask &line = line_[used++];
        const float left = (piece.from + 0.5f) / kScale, right = (piece.to - 0.5f) / kScale;
        line.reset({left, shape_.y, right - left, shape_.h});
        // The points are on a fixed grid, so that a picture looks the same whatever else it holds
        const int first = floor_px((left - 3) / kLineStep), last = ceil_px((right + 3) / kLineStep);
        const auto point = [&](int step) {
            const float x = std::clamp(step * kLineStep, start, end);
            return Point{x, y_at(std::min(level(x), cut(x)))};
        };
        Point before = point(first);
        for (int step = first + 1; step <= last; step++) {
            const Point next = point(step);
            line.add_stroke(before, next, kLineWidth);
            before = next;
        }
    }
}

void FilterGraph::draw_shape(Painter &painter) const {
    const Geometry &g = geometry_;
    const bool solid = values_.solid, dimmed = values_.dimmed;
    const lv_color_t color = solid ? (dimmed ? color::kOff : color::kFilter)
                                   : (dimmed ? color::kKey : color::kFilterShade);
    painter.mask(left_, color);
    painter.mask(right_, color);
    if (!right_.empty()) {
        const float from = (left_.area().x2 + 1) / kScale, to = right_.area().x1 / kScale;
        const float top = y_at(1);
        painter.rect({from, top, to - from, shape_.y + shape_.h - top}, color);
    }
    if (g.notch_half > 0) painter.mask(notch_, color::kPanel);
}

void FilterGraph::draw_line(Painter &painter) const {
    if (values_.solid) return;
    const lv_color_t color = values_.dimmed ? color::kOff : color::kFilter;
    for (size_t i = 0; i < line_.size() && !line_[i].empty(); i++) {
        painter.mask(line_[i], color);
        if (i + 1 < line_.size() && !line_[i + 1].empty()) {
            const float from = (line_[i].area().x2 + 1) / kScale, to = line_[i + 1].area().x1 / kScale;
            painter.rect({from, shape_.y, to - from, kLineWidth}, color);
        }
    }
}

// The filter of the radio behind: a thin gray bracket, with a leg where an end of it is inside the scale
void FilterGraph::draw_bracket(Painter &painter) const {
    const Values &v = values_;
    if (v.radio_high_hz < v.radio_low_hz) return;
    const float scale = static_cast<float>(v.full_scale_hz), y = shape_.y - kNotchMarkRise;
    const float from = shape_.x + std::clamp(v.radio_low_hz / scale, 0.0f, 1.0f) * shape_.w;
    const float to = shape_.x + std::clamp(v.radio_high_hz / scale, 0.0f, 1.0f) * shape_.w;
    const float leg = shape_.y + shape_.h - y;
    painter.rect({from, y, to - from, 1}, color::kIdle);
    if (v.radio_low_hz >= 0) painter.rect({from, y, 1, leg}, color::kIdle);
    if (v.radio_high_hz <= v.full_scale_hz) painter.rect({to - 1, y, 1, leg}, color::kIdle);
}

void FilterGraph::draw(Painter &painter) const {
    draw_bracket(painter);
    if (known(values_)) draw_shape(painter);
    // Over the fill, which it closes at the foot, and under the outline, which ends on it. A flank at an end of the
    // scale reaches past that end, and the line goes with it
    const Geometry &g = geometry_;
    float from = shape_.x, to = shape_.x + shape_.w;
    if (known(values_)) {
        from = std::min(from, g.left - g.flank / 2);
        to = std::max(to, g.right + g.flank / 2);
    }
    painter.rect({from, shape_.y + shape_.h - kBaseLine, to - from, kBaseLine}, color::kUnlit);
    if (known(values_)) {
        draw_line(painter);
        if (g.notch_half > 0 && values_.notch_marked) {
            painter.rect({g.notch - 1, shape_.y - kNotchMarkRise, 2, shape_.h + kNotchMarkRise}, color::kOn);
        }
    }
    const Figure &low = g.low, &high = g.high;
    painter.text(low.text.data(), low.x, shape_.y - kFigureRise, kFigureStyle);
    painter.text(high.text.data(), high.x, shape_.y - kFigureRise, kFigureStyle);
}

}  // namespace ui

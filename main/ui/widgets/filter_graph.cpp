#include "widgets/filter_graph.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {
namespace {
constexpr TextSize kFigureSize = TextSize::k20;
constexpr float kFigureHeight = 18;
constexpr float kFigureGap = 10;
constexpr float kNotchTop = 1.7f;    // Half the width of the notch at the top, in notch widths
constexpr float kNotchBottom = 0.5f;
constexpr float kNotchShare = 1 / 3.0f;  // The most of the filter it may take, so that both sides of a narrow one stay
constexpr float kNotchMarkRise = 4;  // The amber line starts this much above the shape
constexpr float kSideRoom = 16;      // For a notch at one of the ends
constexpr TextStyle kFigureStyle = {.size = kFigureSize, .color = color::kValue, .align = Align::Center};

// Equal edges are possible: the radio lets the two cuts meet
constexpr bool known(const FilterGraph::Values &v) { return v.high_hz >= v.low_hz; }
}  // namespace

void FilterGraph::create(lv_obj_t *parent, const Rect &shape) {
    shape_ = shape;
    const float top = shape.y - kNotchMarkRise;
    create_part(parent, {shape.x - kSideRoom, top, shape.w + 2 * kSideRoom,
                         shape.y + shape.h + kFigureY + kFigureHeight / 2 - top});
}

FilterGraph::Geometry FilterGraph::measure(const Values &v) const {
    Geometry g;
    const float scale = static_cast<float>(v.full_scale_hz);
    const auto at = [&](int hz) { return shape_.x + std::clamp(hz / scale, 0.0f, 1.0f) * shape_.w; };
    g.left = at(v.low_hz);
    g.right = at(v.high_hz);
    g.slope = std::min(shape_.h * 0.45f, std::max(2.0f, (v.high_hz - v.low_hz) * (shape_.w / scale) * 0.25f));

    if (!known(v)) return g;

    const float notch = at(v.notch_hz), width = (v.notch_wide ? 1.7f : 1.0f) * std::max(5.0f, shape_.w * 0.018f);
    if (v.notch_hz > 0 && notch > g.left - width && notch < g.right + width) {
        g.notch = notch;
        g.notch_width = std::clamp((g.right - g.left) * kNotchShare / (2 * kNotchTop), 0.5f, width);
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

    const bool left_moved = now.left != old.left || now.slope != old.slope;
    const bool right_moved = now.right != old.right || now.slope != old.slope;
    if (left_moved || right_moved || values.solid != old_values.solid) values.solid ? make_filled() : make_outline();
    const bool notch_moved = now.notch != old.notch || now.notch_width != old.notch_width;
    if (notch_moved) make_notch();

    if (values.solid != old_values.solid || known(values) != known(old_values) ||
        values.full_scale_hz != old_values.full_scale_hz ||
        values.radio_low_hz != old_values.radio_low_hz || values.radio_high_hz != old_values.radio_high_hz) {
        redraw();
        return;
    }
    // Only the color of the shape. A transmission starts with this, together with most of the screen
    if (values.dimmed != old_values.dimmed) redraw_edge(now.left, now.left + now.slope, now.right - now.slope, now.right);
    if (left_moved) redraw_edge(old.left, old.left + old.slope, now.left, now.left + now.slope);
    if (right_moved) redraw_edge(old.right, old.right - old.slope, now.right, now.right - now.slope);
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

void FilterGraph::redraw_edge(float old_foot, float old_top, float foot, float top) {
    const float left = std::min({old_foot, old_top, foot, top}) - 2, right = std::max({old_foot, old_top, foot, top}) + 2;
    redraw({left, shape_.y - 2, right - left, shape_.h + 3});  // The outline ends 1 below the shape
}

void FilterGraph::redraw_notch(const Geometry &g) {
    if (g.notch_width == 0) return;
    const float half = g.notch_width * kNotchTop + 1;
    redraw({g.notch - half, shape_.y - kNotchMarkRise, 2 * half, shape_.h + kNotchMarkRise});
}

void FilterGraph::redraw_figure(const Figure &figure) {
    const float width = text_width(figure.text.data(), kFigureSize) + 2;
    redraw({figure.x - width / 2, shape_.y + shape_.h + kFigureY - kFigureHeight / 2, width, kFigureHeight});
}

// Only the slopes are pictures. What is between them is a rectangle
void FilterGraph::make_filled() {
    const Geometry &g = geometry_;
    const float bottom = shape_.y + shape_.h;
    const float a = g.left + g.slope, b = g.right - g.slope;
    const Point corners[] = {{g.left, bottom}, {a, shape_.y}, {b, shape_.y}, {g.right, bottom}};
    const bool narrow = g.right - g.left < 2 * g.slope + 4;  // The slopes would share pixels
    // The slopes of a very narrow filter cross, and its top is wider than its foot
    const float from = narrow ? std::min(g.left, b) : g.left, to = narrow ? std::max(g.right, a) : a;
    left_.reset({from, shape_.y, to - from, shape_.h});
    left_.add_polygon(corners, 4);
    right_.reset({b, shape_.y, narrow ? 0 : g.slope, narrow ? 0 : shape_.h});
    right_.add_polygon(corners, 4);
    top_.reset({});
}

// A line 2 wide along the slopes and the top, with sharp corners. Each slope is one shape with the top: no seam
void FilterGraph::make_outline() {
    const Geometry &g = geometry_;
    const float bottom = shape_.y + shape_.h, y = shape_.y;
    const float length = std::hypot(g.slope, shape_.h);
    const float across = shape_.h / length, along = g.slope / length;  // From the middle of a slope to its side
    const float corner = (length - g.slope) / shape_.h;
    const float a = g.left + g.slope, b = g.right - g.slope;
    const Point left[] = {{g.left - across, bottom - along}, {a - corner, y - 1}, {b, y - 1}, {b, y + 1}, {a + corner, y + 1}, {g.left + across, bottom + along}};
    const Point right[] = {{g.right + across, bottom - along}, {b + corner, y - 1}, {a, y - 1}, {a, y + 1}, {b - corner, y + 1}, {g.right - across, bottom + along}};
    left_.reset({g.left - 1, y - 1, g.slope + corner + 1, shape_.h + 2});
    left_.add_polygon(left, 6);
    right_.reset({b - corner, y - 1, g.slope + corner + 1, shape_.h + 2});
    right_.add_polygon(right, 6);
    const float from = (left_.area().x2 + 1) / kScale;
    top_.reset({from, y - 1, right_.area().x1 / kScale - from, 2});
    top_.add_polygon(left, 6);
}

void FilterGraph::make_notch() {
    const Geometry &g = geometry_;
    const float top = g.notch_width * kNotchTop, bottom = g.notch_width * kNotchBottom;
    const float y = shape_.y - 1, end = shape_.y + shape_.h;
    const Point corners[] = {{g.notch - top, y}, {g.notch + top, y}, {g.notch + bottom, end}, {g.notch - bottom, end}};
    notch_.reset({g.notch - top, y, 2 * top, end - y});
    notch_.add_polygon(corners, 4);
}

void FilterGraph::draw_shape(Painter &painter) const {
    const Geometry &g = geometry_;
    const lv_color_t color = values_.dimmed ? color::kOff : color::kFilter;
    painter.mask(left_, color);
    painter.mask(right_, color);
    if (!values_.solid) {
        painter.mask(top_, color);
    } else if (!right_.empty()) {
        const float from = (left_.area().x2 + 1) / kScale, to = right_.area().x1 / kScale;
        painter.rect({from, shape_.y, to - from, shape_.h}, color);
    }
    if (g.notch_width > 0) {
        painter.mask(notch_, color::kPanel);
        if (values_.notch_marked) {
            painter.rect({g.notch - 1, shape_.y - kNotchMarkRise, 2, shape_.h + kNotchMarkRise}, color::kOn);
        }
    }
}

// The filter of the radio behind: a thin gray bracket, with a leg where an end of it is inside the scale
void FilterGraph::draw_outline(Painter &painter) const {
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
    draw_outline(painter);
    if (known(values_)) draw_shape(painter);
    painter.rect({shape_.x, shape_.y + shape_.h, shape_.w, 2}, color::kIdle);
    const Figure &low = geometry_.low, &high = geometry_.high;
    painter.text(low.text.data(), low.x, shape_.y + shape_.h + kFigureY, kFigureStyle);
    painter.text(high.text.data(), high.x, shape_.y + shape_.h + kFigureY, kFigureStyle);
}

}  // namespace ui

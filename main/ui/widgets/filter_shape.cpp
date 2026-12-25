#include "widgets/filter_shape.h"

#include <cmath>
#include <iterator>

namespace ui {
namespace {
// Where the rows of pixels begin and end that are filled completely
float first_row(float top) { return ceil_px(top * kScale) / kScale; }
float last_row(float bottom) { return floor_px(bottom * kScale) / kScale; }
}  // namespace

void FilterShape::set(const Rect &area, float slope, bool solid) {
    area_ = area;
    slope_ = slope;
    solid_ = solid;
    solid ? make_filled() : make_outline();
}

void FilterShape::make_filled() {
    const float right = area_.x + area_.w, bottom = area_.y + area_.h;
    const float a = area_.x + slope_, b = right - slope_;
    const Point corners[] = {{area_.x, bottom}, {a, area_.y}, {b, area_.y}, {right, bottom}};
    const bool narrow = area_.w < 2 * slope_ + 4;  // The slopes would share pixels
    left_.reset({area_.x, area_.y, narrow ? area_.w : slope_, area_.h});
    left_.add_polygon(corners, std::size(corners));
    right_.reset({b, area_.y, narrow ? 0 : slope_, narrow ? 0 : area_.h});
    right_.add_polygon(corners, std::size(corners));
    const float from = (left_.area().x2 + 1) / kScale, to = narrow ? from : right_.area().x1 / kScale;
    top_.reset({from, area_.y, to - from, first_row(area_.y) - area_.y});
    top_.add_polygon(corners, std::size(corners));
    bottom_.reset({from, last_row(bottom), to - from, bottom - last_row(bottom)});
    bottom_.add_polygon(corners, std::size(corners));
}

// A line 2 wide along the slopes and the top, with sharp corners. Each slope is one shape with the top: no seam
void FilterShape::make_outline() {
    const float y = area_.y, right_end = area_.x + area_.w, bottom = y + area_.h;
    const float length = std::hypot(slope_, area_.h);
    const float across = area_.h / length, along = slope_ / length;  // From the middle of a slope to its side
    const float corner = (length - slope_) / area_.h;
    const float a = area_.x + slope_, b = right_end - slope_;
    const Point left[] = {{area_.x - across, bottom - along}, {a - corner, y - 1}, {b, y - 1},
                          {b, y + 1}, {a + corner, y + 1}, {area_.x + across, bottom + along}};
    const Point right[] = {{right_end + across, bottom - along}, {b + corner, y - 1}, {a, y - 1},
                           {a, y + 1}, {b - corner, y + 1}, {right_end - across, bottom + along}};
    left_.reset({area_.x - 1, y - 1, slope_ + corner + 1, area_.h + 2});
    left_.add_polygon(left, std::size(left));
    right_.reset({b - corner, y - 1, slope_ + corner + 1, area_.h + 2});
    right_.add_polygon(right, std::size(right));
    const float from = (left_.area().x2 + 1) / kScale;
    top_.reset({from, y - 1, right_.area().x1 / kScale - from, 2});
    top_.add_polygon(left, std::size(left));
    bottom_.reset({});
}

void FilterShape::draw(Painter &painter, lv_color_t color) const {
    painter.mask(left_, color);
    painter.mask(right_, color);
    painter.mask(top_, color);
    painter.mask(bottom_, color);
    if (solid_ && !right_.empty()) {
        const float from = (left_.area().x2 + 1) / kScale, to = right_.area().x1 / kScale, y = first_row(area_.y);
        painter.rect({from, y, to - from, last_row(area_.y + area_.h) - y}, color);
    }
}

}  // namespace ui

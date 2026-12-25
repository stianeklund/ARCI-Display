#include "widgets/gain_track.h"

#include <algorithm>

namespace ui {

void GainTrack::create(lv_obj_t *parent, float x, float y, float width, const Look &look) {
    x_ = x;
    y_ = y;
    width_ = width;
    look_ = look;
    create_part(parent, area());
}

void GainTrack::move_to(float x, float width) {
    if (x == x_ && width == width_) return;
    x_ = x;
    width_ = width;
    redraw();
    place(obj(), area());
}

Rect GainTrack::area() const {
    return {x_ - look_.marker_width / 2, y_ - look_.marker_height / 2, width_ + look_.marker_width, look_.marker_height};
}

Rect GainTrack::marker() const {
    return {x_ + width_ * fraction_ - look_.marker_width / 2, y_ - look_.marker_height / 2, look_.marker_width,
            look_.marker_height};
}

void GainTrack::set(float fraction, Origin origin) {
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    if (fraction == fraction_ && origin == origin_) return;
    lv_area_t changed = to_px(marker());
    fraction_ = fraction;
    const lv_area_t now = to_px(marker());
    changed.x1 = std::min(changed.x1, now.x1);
    changed.x2 = std::max(changed.x2, now.x2);
    if (origin != origin_) {
        origin_ = origin;
        redraw();
    } else {
        lv_obj_invalidate_area(obj(), &changed);
    }
}

void GainTrack::draw(Painter &painter) const {
    const float top = y_ - look_.thickness / 2;
    const float zero = origin_ == Origin::Middle ? 0.5f : 0.0f;
    const float from = std::min(zero, fraction_), to = std::max(zero, fraction_);
    painter.rect({x_, top, width_, look_.thickness}, color::kUnlit);
    painter.rect({x_ + width_ * from, top, width_ * (to - from), look_.thickness}, color::kReceive);
    if (origin_ == Origin::Middle) {
        painter.rect({x_ + width_ / 2 - 1, y_ - look_.marker_height / 2, 2, look_.marker_height}, color::kOff);
    }
    painter.rect(marker(), look_.marker);
}

}  // namespace ui

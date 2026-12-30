#include "widgets/slider.h"

#include <algorithm>

namespace ui {
namespace {

constexpr float kTrackHeight = 12;
constexpr float kHandleWidth = 40, kHandleHeight = 44;
constexpr float kGripHeight = 20, kGripWidth = 2, kGripPitch = 5;

}  // namespace

void Slider::create(lv_obj_t *parent, const Rect &area, SliderRange range) {
    area_ = area;
    range_ = range;
    value_ = range.min;
    create_part(parent, area);
    lv_obj_add_event_cb(obj(), on_touch, LV_EVENT_ALL, this);
}

float Slider::handle_left(int value) const {
    const float share = static_cast<float>(value - range_.min) / static_cast<float>(range_.max - range_.min);
    return area_.x + (area_.w - kHandleWidth) * std::clamp(share, 0.0f, 1.0f);
}

int Slider::value_at(float x) const {
    const float share = std::clamp((x - area_.x - kHandleWidth / 2) / (area_.w - kHandleWidth), 0.0f, 1.0f);
    const float value = range_.min + share * (range_.max - range_.min);
    return std::clamp(floor_px(value / range_.step + 0.5f) * range_.step, range_.min, range_.max);
}

void Slider::set_value(int value) {
    if (value == value_) return;
    const float before = handle_left(value_), now = handle_left(value);
    value_ = value;
    const float left = std::min(before, now) - 1, right = std::max(before, now) + kHandleWidth + 1;
    redraw({left, area_.y + (area_.h - kHandleHeight) / 2, right - left, kHandleHeight});
}

void Slider::set_dim(bool dim) {
    if (dim == dim_) return;
    dim_ = dim;
    held_ = false;
    lv_obj_set_clickable(obj(), !dim);
    redraw();
}

void Slider::set_action(Callback<int> action) {
    action_ = action;
    lv_obj_set_clickable(obj(), !dim_);
}

void Slider::on_touch(lv_event_t *event) {
    Slider &slider = *static_cast<Slider *>(lv_event_get_user_data(event));
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        slider.held_ = false;
        return;
    }
    if (code == LV_EVENT_PRESSED) {
        slider.held_ = true;
        slider.reported_ = slider.value_;
    } else if (code != LV_EVENT_PRESSING || !slider.held_) {
        return;
    }
    lv_point_t finger;
    lv_indev_get_point(lv_event_get_indev(event), &finger);
    const int value = slider.value_at((static_cast<float>(finger.x) + 0.5f) / kScale);
    if (value == slider.reported_) return;
    slider.reported_ = value;
    slider.action_(value);
}

void Slider::draw(Painter &painter) const {
    const float middle = area_.y + area_.h / 2, left = handle_left(value_), center = left + kHandleWidth / 2;
    const Rect track = {area_.x, middle - kTrackHeight / 2, area_.w, kTrackHeight};
    painter.rect(track, color::kKey);
    if (!dim_) painter.rect({track.x, track.y, center - track.x, track.h}, color::kReceive);
    painter.rect({left, middle - kHandleHeight / 2, kHandleWidth, kHandleHeight}, dim_ ? color::kKey : color::kValue);
    if (dim_) return;
    for (int i = -1; i <= 1; i++) {
        painter.rect({center + i * kGripPitch - kGripWidth / 2, middle - kGripHeight / 2, kGripWidth, kGripHeight}, color::kOff);
    }
}

}  // namespace ui

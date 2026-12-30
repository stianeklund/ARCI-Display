#include "widgets/hold_area.h"

namespace ui {
namespace {
constexpr uint32_t kHoldMs = 500;
}  // namespace

HoldArea::~HoldArea() { stop_timer(); }

void HoldArea::create(lv_obj_t *parent, const Rect &area) {
    create_part(parent, area);
    lv_obj_add_event_cb(obj(), on_touch, LV_EVENT_ALL, this);
    lv_obj_set_press_lock(obj(), false);
}

void HoldArea::set_actions(Action tap, Action hold) {
    tap_ = tap;
    hold_ = hold;
    lv_obj_set_clickable(obj(), true);
}

void HoldArea::stop_timer() {
    if (timer_ != nullptr) lv_timer_delete(timer_);
    timer_ = nullptr;
}

void HoldArea::on_touch(lv_event_t *event) {
    HoldArea &area = *static_cast<HoldArea *>(lv_event_get_user_data(event));
    switch (lv_event_get_code(event)) {
        case LV_EVENT_PRESSED:
            area.stop_timer();
            area.held_ = false;
            area.timer_ = lv_timer_create(
                [](lv_timer_t *timer) {
                    HoldArea &held = *static_cast<HoldArea *>(lv_timer_get_user_data(timer));
                    held.stop_timer();
                    // LVGL keeps it pressed when it or its screen disappears under the finger
                    lv_obj_t *obj = held.obj();
                    if (obj == nullptr || !lv_obj_has_state(obj, LV_STATE_PRESSED) || !lv_obj_is_visible(obj)) return;
                    held.held_ = true;
                    held.hold_();  // Last: it may delete the area
                },
                kHoldMs, &area);
            break;
        case LV_EVENT_RELEASED:
        case LV_EVENT_PRESS_LOST:
        case LV_EVENT_INDEV_RESET: area.stop_timer(); break;
        case LV_EVENT_CLICKED:
            if (!area.held_) area.tap_();
            break;
        default: break;
    }
}

}  // namespace ui

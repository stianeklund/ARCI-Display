#include "widgets/part.h"

namespace ui {
namespace {

lv_obj_t *create_plain(lv_obj_t *parent) {
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

}  // namespace

void place(lv_obj_t *obj, const Rect &area) {
    const lv_area_t to = to_px(area);
    lv_area_t parent;
    lv_obj_update_layout(lv_obj_get_parent(obj));
    lv_obj_get_coords(lv_obj_get_parent(obj), &parent);
    lv_obj_set_pos(obj, to.x1 - parent.x1, to.y1 - parent.y1);
    lv_obj_set_size(obj, lv_area_get_width(&to), lv_area_get_height(&to));
}

lv_obj_t *create_panel(lv_obj_t *parent, const Rect &area, lv_color_t color) {
    lv_obj_t *obj = create_plain(parent);
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    place(obj, area);
    return obj;
}

lv_obj_t *create_screen() {
    lv_obj_t *obj = create_plain(nullptr);
    lv_obj_set_style_bg_color(obj, color::kBackground, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    return obj;
}

Part::~Part() {
    if (obj_ != nullptr) lv_obj_delete(obj_);
}

void Part::create_part(lv_obj_t *parent, const Rect &area) {
    obj_ = create_plain(parent);
    place(obj_, area);
    lv_obj_add_event_cb(obj_, on_event, LV_EVENT_ALL, this);
}

void Part::set_action(Trigger trigger, Action action) {
    trigger_ = trigger;
    action_ = action;
    lv_obj_set_clickable(obj_, action.run != nullptr);
    lv_obj_set_press_lock(obj_, trigger != Trigger::Release);
}

void Part::redraw() { lv_obj_invalidate(obj_); }

void Part::redraw(const Rect &area) {
    const lv_area_t changed = to_px(area);
    lv_obj_invalidate_area(obj_, &changed);
}

void Part::on_event(lv_event_t *event) {
    auto &part = *static_cast<Part *>(lv_event_get_user_data(event));
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DRAW_MAIN) {
        Painter painter(lv_event_get_layer(event));
        part.draw(painter);
    } else if (code == LV_EVENT_DELETE) {
        part.obj_ = nullptr;
    } else if ((code == LV_EVENT_PRESSED && part.trigger_ != Trigger::Release) ||
               (code == LV_EVENT_CLICKED && part.trigger_ == Trigger::Release) ||
               (code == LV_EVENT_LONG_PRESSED_REPEAT && part.trigger_ == Trigger::Repeat)) {
        if (part.action_.run != nullptr) part.action_.run(part.action_.context);
    }
}

}  // namespace ui

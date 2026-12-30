// Base of every part that draws itself: one LVGL object without styles, which is also the touch area.
#pragma once

#include <cstdint>

#include "lvgl.h"
#include "theme/painter.h"

namespace ui {

// A function to call and the object it works on. Calling an empty one does nothing
template <typename... Args>
struct Callback {
    void (*run)(void *context, Args... args) = nullptr;
    void *context = nullptr;
    void operator()(Args... args) const {
        if (run != nullptr) run(context, args...);
    }
};
using Action = Callback<>;

enum class Trigger : uint8_t {
    Press,    // At once. The normal choice
    Release,  // For keys that can transmit: sliding off cancels
};

class Part {
public:
    Part() = default;
    virtual ~Part();
    Part(const Part &) = delete;
    Part &operator=(const Part &) = delete;

    lv_obj_t *obj() const { return obj_; }
    void set_action(Trigger trigger, Action action);

protected:
    // The area is in logical screen units, whatever the parent is. Its parent may be deleted first.
    void create_part(lv_obj_t *parent, const Rect &area);
    void redraw();
    void redraw(const Rect &area);
    virtual void draw(Painter &painter) const = 0;

private:
    static void on_event(lv_event_t *event);

    lv_obj_t *obj_ = nullptr;
    Action action_;
    Trigger trigger_ = Trigger::Press;
};

// Shows nothing and only takes touch
class TouchArea final : public Part {
public:
    void create(lv_obj_t *parent, const Rect &area) { create_part(parent, area); }

private:
    void draw(Painter &) const override {}
};

// A plain filled rectangle, or a container when it is given the colour of what is behind it
lv_obj_t *create_panel(lv_obj_t *parent, const Rect &area, lv_color_t color);

// A container that shows nothing and takes no touch, for parts that are deleted together
lv_obj_t *create_group(lv_obj_t *parent, const Rect &area);

// A black screen without styles or scrolling. It is not shown yet
lv_obj_t *create_screen();

// Position and size in logical screen units, whatever the parent is
void place(lv_obj_t *obj, const Rect &area);

}  // namespace ui

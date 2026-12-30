// A touch area that tells a tap from a hold. It shows nothing.
#pragma once

#include "widgets/part.h"

namespace ui {

class HoldArea final : public Part {
public:
    ~HoldArea() override;
    void create(lv_obj_t *parent, const Rect &area);
    // tap runs when the finger is lifted before the hold, and may be empty. hold runs at once after 500 ms. A finger
    // that slides off does neither
    void set_actions(Action tap, Action hold);

private:
    void draw(Painter &) const override {}
    static void on_touch(lv_event_t *event);
    void stop_timer();

    Action tap_, hold_;
    lv_timer_t *timer_ = nullptr;  // Exists only while the finger could still become a hold
    bool held_ = false;            // This finger was: it is no tap any more
};

}  // namespace ui

// After something else came under the finger, touch is ignored for a moment: the second touch of a double tap was meant
// for what was there before.
#pragma once

#include <cstdint>

#include "lvgl.h"

namespace ui {

class TouchPause {
public:
    static constexpr uint32_t kMs = 400;

    void start() {
        started_ = true;
        started_at_ = lv_tick_get();
    }
    bool active() const { return started_ && lv_tick_elaps(started_at_) < kMs; }

private:
    bool started_ = false;
    uint32_t started_at_ = 0;
};

}  // namespace ui

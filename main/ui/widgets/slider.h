// A track with a large handle. A press anywhere on it jumps there, and a drag continues from that place.
#pragma once

#include "widgets/part.h"

namespace ui {

struct SliderRange {
    int min = 0, max = 100, step = 1;
};

class Slider final : public Part {
public:
    // The touch area. The track runs along its middle, from side to side
    void create(lv_obj_t *parent, const Rect &area, SliderRange range);

    void set_value(int value);
    void set_dim(bool dim);  // Grey, and ignores touch

    // Called for each new value under the finger. The slider itself only moves when set_value is called
    void set_action(Callback<int> action);

private:
    void draw(Painter &painter) const override;
    static void on_touch(lv_event_t *event);
    float handle_left(int value) const;
    int value_at(float x) const;

    Rect area_ = {};
    SliderRange range_;
    Callback<int> action_;
    int value_ = 0;
    int reported_ = 0;
    bool held_ = false;
    bool dim_ = false;
};

}  // namespace ui

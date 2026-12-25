// The figures below the track of a value that is being turned.
#pragma once

#include <array>

#include "main_screen/turned_value.h"
#include "widgets/part.h"

namespace ui {

class TickRow final : public Part {
public:
    using Ticks = std::array<TurnedValue::Tick, TurnedValue::kMaxTicks>;

    // y is the centre of the figures. They stay between x and x + width, also at the ends of the track
    void create(lv_obj_t *parent, float x, float y, float width, float track_x, float track_width);
    void set(const Ticks &ticks);  // Texts are copied

private:
    struct Figure {
        std::array<char, 8> text = {};
        float at = 0;
        bool operator==(const Figure &) const = default;
    };
    void draw(Painter &painter) const override;

    std::array<Figure, TurnedValue::kMaxTicks> figures_ = {};
    float x_ = 0, y_ = 0, width_ = 0, track_x_ = 0, track_width_ = 0;
};

}  // namespace ui

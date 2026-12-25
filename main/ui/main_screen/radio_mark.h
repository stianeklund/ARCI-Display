// The mark at the top right that says what the radio does: RX, TX or LINK LOST.
#pragma once

#include "widgets/part.h"

namespace ui {

class RadioMark final : public Part {
public:
    enum class State : uint8_t { Receive, Transmit, LinkLost };

    void create(lv_obj_t *parent);
    void set(State state);

private:
    void draw(Painter &painter) const override;

    State state_ = State::Receive;
};

}  // namespace ui

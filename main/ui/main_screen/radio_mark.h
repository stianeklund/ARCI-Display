// The mark in the top panel that says what the radio does: RX, TX, or why there is no link: NO ARCI or REMOTE LOST.
#pragma once

#include "main_screen/radio_state.h"
#include "widgets/part.h"

namespace ui {

class RadioMark final : public Part {
public:
    void create(lv_obj_t *parent, float x);
    void set(RadioState state, bool remote_lost);  // Not for a radio that is off

private:
    enum class Mark : uint8_t { Receive, Transmit, NoArci, RemoteLost };

    void draw(Painter &painter) const override;

    static const char *text_of(Mark mark);
    Rect box(Mark mark) const;

    float x_ = 0;
    Mark mark_ = Mark::Receive;
};

}  // namespace ui

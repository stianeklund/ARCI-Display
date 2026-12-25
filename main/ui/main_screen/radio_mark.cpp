#include "main_screen/radio_mark.h"

#include "main_screen/layout.h"

namespace ui {

Rect RadioMark::box(RadioState state) const { return {x_, main_layout::kFirstLineY - 15, state == RadioState::NoLink ? 114.0f : 44.0f, 30}; }

void RadioMark::create(lv_obj_t *parent, float x) {
    x_ = x;
    create_part(parent, box(RadioState::NoLink));
}

void RadioMark::set(RadioState state) {
    if (state == state_) return;
    const bool any_long = state == RadioState::NoLink || state_ == RadioState::NoLink;
    state_ = state;
    redraw(box(any_long ? RadioState::NoLink : state));
}

void RadioMark::draw(Painter &painter) const {
    const bool receive = state_ == RadioState::Receive, lost = state_ == RadioState::NoLink;
    const Rect mark = box(state_);
    if (receive) {
        painter.frame(mark, color::kReceive);
    } else {
        painter.rect(mark, color::kTransmit);
    }
    painter.text(lost ? "LINK LOST" : receive ? "RX" : "TX", mark.x + mark.w / 2, main_layout::kFirstLineY,
                 {.size = TextSize::k20, .color = receive ? color::kReceive : color::kValue, .align = Align::Center});
}

}  // namespace ui

#include "main_screen/radio_mark.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
constexpr Rect kShort = {top_layout::kRightX, 12, 50, 30};
constexpr Rect kLong = {top_layout::kRightX, 12, 114, 30};
}  // namespace

void RadioMark::create(lv_obj_t *parent) { create_part(parent, kLong); }

void RadioMark::set(State state) {
    if (state == state_) return;
    const bool any_long = state == State::LinkLost || state_ == State::LinkLost;
    state_ = state;
    redraw(any_long ? kLong : kShort);
}

void RadioMark::draw(Painter &painter) const {
    const bool receive = state_ == State::Receive, lost = state_ == State::LinkLost;
    const Rect &box = lost ? kLong : kShort;
    if (receive) {
        painter.frame(box, color::kReceive);
    } else {
        painter.rect(box, color::kTransmit);
    }
    painter.text(lost ? "LINK LOST" : receive ? "RX" : "TX", box.x + box.w / 2, main_layout::kFirstLineY,
                 {.size = TextSize::k20, .color = receive ? color::kReceive : color::kValue, .align = Align::Center});
}

}  // namespace ui

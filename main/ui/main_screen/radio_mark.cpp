#include "main_screen/radio_mark.h"

#include "main_screen/layout.h"
#include "theme/typography.h"

namespace ui {

const char *RadioMark::text_of(Mark mark) {
    switch (mark) {
        case Mark::Receive: return "RX";
        case Mark::Transmit: return "TX";
        case Mark::NoArci: return "NO ARCI";
        case Mark::RemoteLost: break;
    }
    return "REMOTE LOST";
}

// RX and TX share one width. The marks without a link are as wide as their text needs
Rect RadioMark::box(Mark mark) const {
    const bool radio = mark == Mark::Receive || mark == Mark::Transmit;
    const float width = radio ? 44 : text_width(text_of(mark), TextSize::k20) + 30;
    return {x_, main_layout::kFirstLineY - 15, width, 30};
}

void RadioMark::create(lv_obj_t *parent, float x) {
    x_ = x;
    create_part(parent, box(Mark::RemoteLost));  // The widest
}

void RadioMark::set(RadioState state, bool remote_lost) {
    const Mark mark = state == RadioState::NoLink    ? (remote_lost ? Mark::RemoteLost : Mark::NoArci)
                      : state == RadioState::Receive ? Mark::Receive
                                                     : Mark::Transmit;
    if (mark == mark_) return;
    const Rect old = box(mark_), now = box(mark);
    mark_ = mark;
    redraw(old.w > now.w ? old : now);
}

void RadioMark::draw(Painter &painter) const {
    const bool receive = mark_ == Mark::Receive;
    const Rect mark = box(mark_);
    if (receive) {
        painter.frame(mark, color::kReceive);
    } else {
        painter.rect(mark, color::kTransmit);
    }
    painter.text(text_of(mark_), mark.x + mark.w / 2, main_layout::kFirstLineY,
                 {.size = TextSize::k20, .color = receive ? color::kReceive : color::kValue, .align = Align::Center});
}

}  // namespace ui

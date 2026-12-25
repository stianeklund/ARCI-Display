#include "main_screen/strip_option.h"

#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

constexpr float kTouchSide = 3, kTouchY = main_layout::kBottomRowY + 3;  // Down to the edge of the screen
constexpr float kFrameWidth = 3;

template <size_t Size>
bool copy_text(char (&to)[Size], const char *text, TextSize size) {
    char copy[Size];
    fit_text(text, kWidth, size, copy, Size);  // Only copied: the strip chose a size that fits
    if (std::strcmp(copy, to) == 0) return false;
    std::memcpy(to, copy, Size);
    return true;
}

}  // namespace

void StripCell::create(lv_obj_t *strip, int number, Callback<int> on_touch) {
    number_ = number;
    on_touch_ = on_touch;
    create_part(strip, {0, kTouchY, 1, kHeight - kTouchY});
}

void StripCell::show(const StripOption &option, const Rect &key, TextSize size) {
    if (key.x != key_.x || key.w != key_.w) {
        place(obj(), {key.x - kTouchSide, kTouchY, key.w + 2 * kTouchSide, kHeight - kTouchY});
    }
    bool changed = key.x != key_.x || key.w != key_.w || size != size_ || option.chosen != chosen_ || option.transmits != transmits_;
    key_ = key;
    size_ = size;
    chosen_ = option.chosen;
    transmits_ = option.transmits;
    changed |= copy_text(label_, option.label, size);
    changed |= copy_text(note_, option.note, TextSize::k16);
    set_action(transmits_ ? Trigger::Release : Trigger::Press, {[](void *context) {
                                                                    const auto &cell = *static_cast<StripCell *>(context);
                                                                    cell.on_touch_(cell.number_);
                                                                },
                                                                this});
    if (changed) redraw(key_);
}

void StripCell::draw(Painter &painter) const {
    if (!painter.visible(to_px(key_))) return;
    painter.rect(key_, chosen_ ? color::kOn : color::kKey);
    if (transmits_) painter.frame(key_, color::kTransmit, kFrameWidth);
    const float x = key_.x + key_.w / 2, y = key_.y + key_.h / 2;
    const bool noted = note_[0] != 0;
    painter.text(label_, x, noted ? y - 10 : y,
                 {.size = size_, .color = chosen_ ? color::kOnInk : color::kValue, .align = Align::Center});
    if (!noted) return;
    painter.text(note_, x, y + 15,
                 {.size = TextSize::k16,
                  .color = chosen_ ? color::kOnInk : transmits_ ? color::kTransmit : color::kIdle,
                  .align = Align::Center});
}

}  // namespace ui

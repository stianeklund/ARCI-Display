#include "main_screen/strip_option.h"

#include <cstring>

#include "widgets/knob_mark.h"

namespace ui {
namespace {

constexpr float kFrameWidth = 3;
constexpr float kTextMargin = 8;  // Both sides together
constexpr float kFKeyX = 12, kMacroX = 48, kMacroMargin = 58;
constexpr TextSize kMacroSizes[] = {TextSize::k20, TextSize::k18, TextSize::k16};

bool equal(const Rect &a, const Rect &b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

template <size_t Size>
bool copy_text(char (&to)[Size], const char *text, float width, const Letters &letters) {
    static_assert(Size > sizeof "…", "fit_text needs room for the dots");
    char copy[Size];
    fit_text(text, width, letters.size, copy, Size, letters.weight);
    if (std::strcmp(copy, to) == 0) return false;
    std::memcpy(to, copy, Size);
    return true;
}

}  // namespace

void StripCell::create(lv_obj_t *strip, int number, Callback<int> on_touch) {
    number_ = number;
    on_touch_ = on_touch;
    create_part(strip, {});
}

void StripCell::show(const StripOption &option, const Place &place) {
    if (!equal(place.touch, place_.touch)) ui::place(obj(), place.touch);
    bool changed = !equal(place.key, place_.key) || option.chosen != chosen_ || option.transmits != transmits_ ||
                   option.available != available_ || option.marked != marked_;
    place_ = place;
    chosen_ = option.chosen;
    transmits_ = option.transmits;
    available_ = option.available;
    marked_ = option.marked;
    const bool f_key = option.f_key[0] != 0;
    const float text_width = place.key.w - (f_key ? kMacroMargin : kTextMargin);
    // The name of a macro looks the same as on the page of the macros
    const Letters letters = f_key ? fitting_letters(option.label, text_width, kMacroSizes) : Letters{place.size, Weight::Wide};
    changed |= letters != letters_;
    letters_ = letters;
    changed |= copy_text(label_, option.label, text_width, letters);
    changed |= copy_text(note_, option.note, text_width, {TextSize::k16, Weight::Wide});
    changed |= copy_text(f_key_, option.f_key, kMacroX, {TextSize::k18, Weight::Bold});
    set_action(transmits_ || f_key ? Trigger::Release : Trigger::Press, {[](void *context) {
                                                                    const auto &cell = *static_cast<StripCell *>(context);
                                                                    cell.on_touch_(cell.number_);
                                                                },
                                                                this});
    if (changed) redraw(place_.key);
}

void StripCell::draw(Painter &painter) const {
    const Rect &key = place_.key;
    if (!painter.visible(to_px(key))) return;
    painter.rect(key, chosen_ ? color::kOn : color::kKey);
    if (transmits_) painter.frame(key, color::kTransmit, kFrameWidth);
    if (marked_) painter.rect({key.x, key.y, kKnobMarkWidth, key.h}, chosen_ ? color::kOnInk : color::kOn);
    const float x = key.x + key.w / 2, y = key.y + key.h / 2;
    if (f_key_[0] != 0) {
        painter.text(f_key_, key.x + kFKeyX, y, {.size = TextSize::k18, .color = available_ ? color::kOn : color::kOff});
        painter.text(label_, key.x + kMacroX, y,
                     {.size = letters_.size, .color = available_ ? color::kValue : color::kOff, .weight = letters_.weight});
        return;
    }
    const bool noted = note_[0] != 0;
    painter.text(label_, x, noted ? y - 10 : y,
                 {.size = letters_.size,
                  .color = chosen_ ? color::kOnInk : available_ ? color::kValue : color::kOff,
                  .align = Align::Center,
                  .weight = letters_.weight});
    if (!noted) return;
    painter.text(note_, x, y + 15,
                 {.size = TextSize::k16,
                  .color = chosen_ ? color::kOnInk : transmits_ ? color::kTransmit : color::kIdle,
                  .align = Align::Center,
                  .weight = Weight::Wide});
}

}  // namespace ui

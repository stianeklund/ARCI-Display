#include "settings/text_field.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace ui {
namespace {

constexpr float kMargin = 12, kLabelY = 14, kTextY = 38, kUnderline = 4;
constexpr float kTextTop = 20;  // Of letters with an accent
constexpr float kCaretY = 25, kCaretWidth = 3, kCaretHeight = 26;

float width_of(const char *text, int first, int end, TextSize size) {
    char part[68];
    const int length = std::clamp(end - first, 0, static_cast<int>(sizeof part) - 1);
    std::memcpy(part, text + first, length);
    part[length] = 0;
    return text_width(part, size);
}

}  // namespace

void draw_field_box(Painter &painter, const Rect &box, const char *label, bool focused) {
    painter.rect(box, color::kKey);
    if (focused) painter.rect({box.x, box.y + box.h - kUnderline, box.w, kUnderline}, color::kOn);
    painter.text(label, box.x + kMargin, box.y + kLabelY,
                 {.size = TextSize::k16, .color = focused ? color::kOn : color::kIdle});
}

void TextField::create(lv_obj_t *parent, const Rect &box, const char *label, Callback<int> action) {
    box_ = box;
    label_ = label;
    action_ = action;
    create_part(parent, {box.x, box.y - kReach, box.w, box.h + 2 * kReach});
    lv_obj_set_clickable(obj(), true);
    lv_obj_add_event_cb(obj(), on_touch, LV_EVENT_PRESSED, this);
}

TextField::Window TextField::window_for(int caret) const {
    static constexpr TextSize kSizes[] = {TextSize::k28, TextSize::k24, TextSize::k22};
    const float room = box_.w - 28;
    Window window = {.first = 0, .end = static_cast<int>(std::strlen(text_)), .size = TextSize::k28};
    window.size = fitting_size(text_, room, kSizes, std::size(kSizes));
    while (width_of(text_, window.first, window.end, window.size) > room) {
        if (window.end - caret > caret - window.first) window.end = index_before(text_, window.end);
        else window.first = index_after(text_, window.first);
    }
    return window;
}

float TextField::x_of(int index) const { return box_.x + kMargin + width_of(text_, window_.first, index, window_.size); }

int TextField::index_at(float x) const {
    int index = window_.first;
    while (index < window_.end) {
        const int next = index_after(text_, index);
        if (x_of(next) - width_of(text_, index, next, window_.size) / 2 >= x) break;
        index = next;
    }
    return index;
}

void TextField::show(const TextFieldValue &value) {
    char before[sizeof text_];
    std::memcpy(before, text_, sizeof text_);
    const float old_end = x_of(window_.end), old_caret = x_of(std::max(caret_, 0));
    const Window old_window = window_;
    const int caret_before = caret_;
    std::snprintf(text_, sizeof text_, "%s", value.text);
    const int length = static_cast<int>(std::strlen(text_));
    caret_ = std::min(value.caret, length);
    window_ = window_for(caret_ < 0 ? length : caret_);

    const bool transmits_changed = value.transmits != transmits_;
    const bool note_changed = std::strncmp(value.note, note_, sizeof note_ - 1) != 0;
    const float old_note = text_width(note_, TextSize::k16);
    transmits_ = value.transmits;
    std::snprintf(note_, sizeof note_, "%s", value.note);
    const float label_end = box_.x + kMargin + text_width(label_, TextSize::k16), right_end = box_.x + box_.w - kMargin;
    if ((caret_ < 0) != (caret_before < 0)) {
        redraw({box_.x + kMargin - 2, box_.y, label_end - box_.x - kMargin + 4, kCaretY - 2});
        redraw({box_.x, box_.y + box_.h - kUnderline, box_.w, kUnderline});
    }
    if (transmits_changed) redraw({label_end + 2, box_.y, 110, kCaretY - 2});
    if (note_changed) {
        const float width = std::max(old_note, text_width(note_, TextSize::k16));
        redraw({right_end - width - 2, box_.y, width + 4, kCaretY - 2});
    }

    const int same = static_cast<int>(std::mismatch(text_, text_ + sizeof text_, before).first - text_);
    const bool text_changed = same < static_cast<int>(sizeof text_);
    if (!text_changed && caret_ == caret_before && window_ == old_window) return;
    float left = box_.x + kMargin, right = std::max(old_end, x_of(window_.end)) + kCaretWidth;
    if (window_.first == old_window.first && window_.size == old_window.size) {
        // Only from the first difference. The letter before it may move a little, by its distance to the next one
        const float new_caret = caret_ < 0 ? old_caret : x_of(caret_), before_caret = caret_before < 0 ? new_caret : old_caret;
        left = std::min(new_caret, before_caret);
        const int changed = index_before(text_, same + 1);  // The start of the letter with that byte
        if (text_changed) left = std::min(left, x_of(std::max(window_.first, index_before(text_, changed))));
        else right = std::max(new_caret, before_caret) + kCaretWidth;
    }
    redraw({left - 2, box_.y + kTextTop, right - left + 4, box_.h - kUnderline - kTextTop});
}

void TextField::on_touch(lv_event_t *event) {
    const TextField &field = *static_cast<TextField *>(lv_event_get_user_data(event));
    lv_point_t finger;
    lv_indev_get_point(lv_event_get_indev(event), &finger);
    field.action_(field.index_at((static_cast<float>(finger.x) + 0.5f) / kScale));
}

void TextField::draw(Painter &painter) const {
    const bool focused = caret_ >= 0;
    draw_field_box(painter, box_, label_, focused);
    if (transmits_) {
        painter.text("TRANSMITS", box_.x + 26 + text_width(label_, TextSize::k16), box_.y + kLabelY,
                     {.size = TextSize::k16, .color = color::kTransmit});
    }
    painter.text(note_, box_.x + box_.w - kMargin, box_.y + kLabelY, {.size = TextSize::k16, .align = Align::Right});
    char visible[sizeof text_];
    const int length = window_.end - window_.first;
    std::memcpy(visible, text_ + window_.first, length);
    visible[length] = 0;
    painter.text(visible, box_.x + kMargin, box_.y + kTextY, {.size = window_.size});
    if (focused) painter.rect({x_of(caret_), box_.y + kCaretY, kCaretWidth, kCaretHeight}, color::kOn);
}

}  // namespace ui

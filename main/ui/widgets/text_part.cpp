#include "widgets/text_part.h"

#include <algorithm>
#include <cstring>

namespace ui {
namespace {
constexpr float kMargin = 2;  // Letters may reach a little outside their width
constexpr float kLineHeight = 1.2f;
}  // namespace

float TextPart::left_edge(float width) const {
    switch (style_.align) {
        case Align::Left: return x_;
        case Align::Center: return x_ - width / 2;
        case Align::Right: return x_ - width;
    }
    return x_;
}

Rect TextPart::area() const {
    const float height = static_cast<float>(style_.size) * kLineHeight;
    return {left_edge(max_width_) - kMargin, y_ - height / 2, max_width_ + 2 * kMargin, height};
}

void TextPart::create(lv_obj_t *parent, float x, float y, float max_width, const TextStyle &style, const char *text) {
    x_ = x;
    y_ = y;
    max_width_ = max_width;
    style_ = style;
    strncpy(text_.data(), text, text_.size() - 1);
    width_ = text_width(text_.data(), style_.size, style_.weight);
    create_part(parent, area());
}

void TextPart::move_to(float y) {
    if (y == y_) return;
    y_ = y;
    place(obj(), area());
}

void TextPart::move_across(float x) {
    if (x == x_) return;
    x_ = x;
    place(obj(), area());
}

void TextPart::set(const char *text) {
    std::array<char, 24> next = {};
    strncpy(next.data(), text, next.size() - 1);
    if (next == text_) return;
    const float old_width = width_;
    const float new_width = text_width(next.data(), style_.size, style_.weight);
    float left = std::min(left_edge(old_width), left_edge(new_width));
    const float right = std::max(left_edge(old_width) + old_width, left_edge(new_width) + new_width);
    if (style_.align == Align::Left) {
        size_t same = std::mismatch(next.begin(), next.end(), text_.begin()).first - next.begin();
        while (same > 0 && (next[same] & 0xC0) == 0x80) same--;  // Not inside a character
        std::array<char, 24> start = {};
        std::copy_n(next.begin(), same, start.begin());
        left += text_width(start.data(), style_.size, style_.weight);
    }
    text_ = next;
    width_ = new_width;
    const float height = static_cast<float>(style_.size) * kLineHeight;
    redraw({left - kMargin, y_ - height / 2, right - left + 2 * kMargin, height});
}

void TextPart::draw(Painter &painter) const { painter.text(text_.data(), x_, y_, style_); }

}  // namespace ui

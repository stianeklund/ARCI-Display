#include "widgets/frequency.h"

#include <algorithm>
#include <cstring>

namespace ui {
namespace {

// Cell widths in whole pixels, so that equal digits always have equal space between them. The design has
// 56.5 and 35.3, 32.9 and 20.6, 92.4 and 57.8, 53.5 and 33.4. These numbers keep the digits closest to it:
// on average within half a pixel.
struct Cells {
    int digit, point;
};
constexpr Cells cells(DigitFont font) {
    switch (font) {
        case DigitFont::Second: return kWide ? Cells{53, 35} : Cells{33, 20};
        case DigitFont::Top: return kWide ? Cells{64, 40} : Cells{39, 24};
        case DigitFont::Small: return kWide ? Cells{27, 17} : Cells{16, 10};
        case DigitFont::Main: break;
    }
    return kWide ? Cells{92, 59} : Cells{56, 36};
}
constexpr int full_width(DigitFont font) { return 8 * cells(font).digit + 2 * cells(font).point; }

constexpr float kCaretGap = 4;
constexpr float kCaretWidth = 5;
constexpr float kBelowDigits = 3;  // Round digits go a little below the line

void format(uint32_t hz, char (&out)[Frequency::kMaxLength + 1]) {
    int length = 9;  // 0.000.000
    for (uint32_t limit = 10'000'000; length < static_cast<int>(Frequency::kMaxLength) && hz >= limit; limit *= 10) {
        length++;
    }
    out[length] = 0;
    for (int i = 0; i < length; i++) {
        const bool point = i == 3 || i == 7;
        out[length - 1 - i] = point ? '.' : static_cast<char>('0' + hz % 10);
        if (!point) hz /= 10;
    }
}

}  // namespace

void Frequency::create(lv_obj_t *parent, DigitFont font, float left, float top, float leftmost) {
    font_ = font;
    left_ = left;
    top_ = top;
    left_px_ = floor_px((left + frequency_width(font) / 2) * kScale - full_width(font) / 2.0f + 0.5f);
    leftmost_px_ = px(leftmost);
    const float digit = digit_em(font) * kDigitEm;  // Room for a ninth digit, and for ten typed ones and the caret
    // A bound moves them to the right by up to one digit
    const float digits = leftmost > kNoBound ? 12 : 11;
    create_part(parent, {left - digit - 1, top, digit * digits + kCaretGap + kCaretWidth + 2,
                         digit_height(font) + kBelowDigits});
}

void Frequency::show(uint32_t hz, lv_color_t color) {
    char text[kMaxLength + 1];
    format(hz, text);
    change(text, false, color);
}

void Frequency::show_typed(const char *text, lv_color_t color) { change(text, true, color); }

void Frequency::change(const char *text, bool typed, lv_color_t color) {
    if (typed != typed_ || !lv_color_eq(color, color_)) {
        redraw();
    } else {
        redraw_changed(text);
    }
    typed_ = typed;
    color_ = color;
    lv_strlcpy(text_, text, sizeof text_);
}

void Frequency::redraw_changed(const char *text) {
    const int old_length = static_cast<int>(strlen(text_));
    const int length = static_cast<int>(strnlen(text, kMaxLength));
    if (typed_) {
        int same = 0;
        while (same < length && text[same] == text_[same]) same++;
        if (same == length && length == old_length) return;
        if (start(text, true) != start(text_, true)) {
            redraw();
            return;
        }
        redraw_columns(start(text, true) + width(text, same), px(std::max(caret_x(text_), caret_x(text)) + kCaretWidth));
        return;
    }
    // From the last digit to the first. Neighbors that change together are one area
    int x = start(text, false) + width(text, length);
    if (x != start(text_, false) + width(text_, old_length)) {  // At the bound, where the last digit moves
        redraw();
        return;
    }
    int changed_until = x;
    for (int i = 1; i <= std::max(length, old_length); i++) {
        const char before = i <= old_length ? text_[old_length - i] : 0;
        const char after = i <= length ? text[length - i] : 0;
        const int cell_left = x - advance(after != 0 ? after : before);
        if (before == after) {
            redraw_columns(x, changed_until);
            changed_until = cell_left;
        }
        x = cell_left;
    }
    redraw_columns(x, changed_until);
}

void Frequency::redraw_columns(int left, int right) {
    if (left >= right) return;
    const float below = static_cast<float>(digit_font(font_)->base_line) / kScale;  // Round digits go below the line
    redraw({left / kScale, top_, (right - left) / kScale, digit_height(font_) + below});
}

int Frequency::advance(char character) const { return character == '.' ? cells(font_).point : cells(font_).digit; }

int Frequency::width(const char *text, size_t length) const {
    int total = 0;
    for (size_t i = 0; i < length; i++) total += advance(text[i]);
    return total;
}

int Frequency::start(const char *text, bool typed) const {
    const int over = width(text, strnlen(text, kMaxLength)) - full_width(font_);
    return std::max(left_px_ - (typed ? std::max(0, over) : over), leftmost_px_);
}

float Frequency::left_edge() const { return start(text_, typed_) / kScale; }

float Frequency::right_edge() const {
    if (typed_) return caret_x(text_) + kCaretWidth;
    return (start(text_, false) + width(text_, strlen(text_))) / kScale;
}

float Frequency::caret_x(const char *text) const {
    const float shift = (left_px_ - start(text, true)) / kScale;
    float ems = 0;
    for (; *text != 0; text++) ems += *text == '.' ? kPointEm : kDigitEm;
    return left_ + digit_em(font_) * ems + kCaretGap - shift;
}

void Frequency::draw(Painter &painter) const {
    const float height = digit_height(font_);
    const int baseline = px(top_ + height);
    const lv_area_t &clip = painter.clip();
    int x = start(text_, typed_);
    for (const char *at = text_; *at != 0; at++) {
        const int adv = advance(*at);
        if (x > clip.x2 + 8) break;
        if (x + adv > clip.x1) {
            painter.digit_px(*at, x, baseline, font_, color_);
        }
        x += adv;
    }
    if (typed_) painter.rect({caret_x(text_), top_, kCaretWidth, height}, color::kOn);
}

}  // namespace ui

#include "widgets/frequency.h"

#include <algorithm>
#include <cstring>

namespace ui {
namespace {

// Cell widths in whole pixels, so that equal digits always have equal space between them. The design has
// 57.1 and 37.7, 31.2 and 20.6, 93.5 and 61.7, 50.7 and 33.4. These numbers keep the digits closest to it:
// on average within half a pixel.
struct Cells {
    int digit, point;
};
constexpr Cells cells(DigitFont font) {
    if (font == DigitFont::Main) return kWide ? Cells{93, 63} : Cells{57, 38};
    return kWide ? Cells{51, 33} : Cells{31, 21};
}
constexpr int full_width(DigitFont font) { return 8 * cells(font).digit + 2 * cells(font).point; }

constexpr float kCaretGap = 4;
constexpr float kCaretWidth = 5;
constexpr float kStepGap = 7;
constexpr float kStepHeight = 4;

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

void Frequency::create(lv_obj_t *parent, DigitFont font, float left, float top) {
    font_ = font;
    left_ = left;
    top_ = top;
    left_px_ = floor_px((left + frequency_width(font) / 2) * kScale - full_width(font) / 2.0f + 0.5f);
    const float digit = digit_em(font) * kDigitEm;  // Room for a ninth digit, and for ten typed ones and the caret
    create_part(parent, {left - digit - 1, top, digit * 11 + kCaretGap + kCaretWidth + 2,
                         digit_height(font) + kStepGap + kStepHeight});
}

void Frequency::show(uint32_t hz, lv_color_t color) {
    char text[kMaxLength + 1];
    format(hz, text);
    change(text, false, color);
}

void Frequency::show_typed(const char *text, lv_color_t color) { change(text, true, color); }

void Frequency::show_step(int digit, lv_color_t color) {
    if (digit == step_digit_ && lv_color_eq(color, step_color_)) return;
    if (step_digit_ >= 0) redraw(step_line(step_digit_));
    if (digit >= 0) redraw(step_line(digit));
    step_digit_ = digit;
    step_color_ = color;
}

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
        if (typed_left(text) != typed_left(text_)) {
            redraw();
            return;
        }
        redraw_columns(typed_left(text) + width(text, same), px(std::max(caret_x(text_), caret_x(text)) + kCaretWidth));
        return;
    }
    // From the last digit to the first. Neighbours that change together are one area
    int x = left_px_ + full_width(font_);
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

int Frequency::typed_left(const char *text) const {
    return left_px_ - std::max(0, width(text, strnlen(text, kMaxLength)) - full_width(font_));
}

float Frequency::caret_x(const char *text) const {
    const float shift = (left_px_ - typed_left(text)) / kScale;
    float ems = 0;
    for (; *text != 0; text++) ems += *text == '.' ? kPointEm : kDigitEm;
    return left_ + digit_em(font_) * ems + kCaretGap - shift;
}

Rect Frequency::step_line(int digit) const {
    const float cell = digit_em(font_) * kDigitEm;
    const float point = digit_em(font_) * kPointEm;
    const float x = left_ + frequency_width(font_) - cell * (digit + 1) - point * (digit / 3);
    return {x + cell * 0.06f, top_ + digit_height(font_) + kStepGap, cell * 0.88f, kStepHeight};
}

void Frequency::draw(Painter &painter) const {
    const lv_font_t *face = digit_font(font_);
    const float height = digit_height(font_);
    int x = typed_ ? typed_left(text_) : left_px_ + full_width(font_) - width(text_, strlen(text_));
    for (const char *at = text_; *at != 0; at++) {
        // The letter's own width as the cell puts it exactly at x
        painter.digit(*at, x / kScale, lv_font_get_glyph_width(face, *at, 0) / kScale, top_ + height, font_, color_);
        x += advance(*at);
    }
    if (typed_) {
        painter.rect({caret_x(text_), top_, kCaretWidth, height}, color::kOn);
    } else if (step_digit_ >= 0) {
        painter.rect(step_line(step_digit_), step_color_);
    }
}

}  // namespace ui

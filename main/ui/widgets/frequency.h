// A frequency in large digits, or one that is being typed. Only the digits that change are drawn again.
#pragma once

#include <cstddef>
#include <cstdint>

#include "widgets/part.h"

namespace ui {

constexpr float digit_height(DigitFont font) {
    switch (font) {
        case DigitFont::Second: return kWide ? 52 : 48;
        case DigitFont::Top: return kWide ? 94 / 1.5f : 56;
        case DigitFont::Small: return kWide ? 40 / 1.5f : 24;
        case DigitFont::Main: break;
    }
    return kWide ? 90 : 82;
}
constexpr float digit_em(DigitFont font) { return digit_height(font) / 0.77f; }
inline constexpr float kDigitEm = 0.528f;
inline constexpr float kPointEm = 0.33f;
// Width of 88.888.888, of digits of this height and of a font
constexpr float width_of_digits(float height) { return height / 0.77f * (8 * kDigitEm + 2 * kPointEm); }
constexpr float frequency_width(DigitFont font) { return width_of_digits(digit_height(font)); }

class Frequency : public Part {
public:
    static constexpr size_t kMaxLength = 11;  // 999.999.999
    static constexpr float kNoBound = -1000;

    // The digits stand between top and top + digit_height(font). left is where 88.888.888 and typed text begin.
    // Nothing starts left of leftmost: what would, stands further right instead
    void create(lv_obj_t *parent, DigitFont font, float left, float top, float leftmost = kNoBound);

    // The last digit always stands at the same place
    void show(uint32_t hz, lv_color_t color);
    // Starts at the left, with a caret after the last character. The text has digits and points only.
    // A ninth digit pushes the others to the left
    void show_typed(const char *text, lv_color_t color);

    // Of what is shown, the caret included
    float left_edge() const;
    float right_edge() const;

private:
    void change(const char *text, bool typed, lv_color_t color);
    void redraw_changed(const char *text);
    void redraw_columns(int left, int right);
    int advance(char character) const;
    int width(const char *text, size_t length) const;
    int start(const char *text, bool typed) const;  // Of the first character
    float caret_x(const char *text) const;
    void draw(Painter &painter) const override;

    DigitFont font_ = DigitFont::Main;
    float left_ = 0, top_ = 0;
    int left_px_ = 0;  // Of the first digit in 88.888.888
    int leftmost_px_ = 0;
    char text_[kMaxLength + 1] = {};
    bool typed_ = false;
    lv_color_t color_ = {};
};

}  // namespace ui

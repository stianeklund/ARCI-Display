// A frequency in large digits, or one that is being typed. Only the digits that change are drawn again.
#pragma once

#include <cstddef>
#include <cstdint>

#include "widgets/part.h"

namespace ui {

constexpr float digit_height(DigitFont font) {
    if (font == DigitFont::Main) return kWide ? 96 : 88;
    return kWide ? 52 : 48;
}
constexpr float digit_em(DigitFont font) { return digit_height(font) / 0.77f; }
inline constexpr float kDigitEm = 0.5f;
inline constexpr float kPointEm = 0.33f;
// Width of 88.888.888
constexpr float frequency_width(DigitFont font) { return digit_em(font) * (8 * kDigitEm + 2 * kPointEm); }

class Frequency : public Part {
public:
    static constexpr size_t kMaxLength = 11;  // 999.999.999

    // The digits stand between top and top + digit_height(font). left is where 88.888.888 and typed text begin.
    void create(lv_obj_t *parent, DigitFont font, float left, float top);

    // The last digit always stands at the same place
    void show(uint32_t hz, lv_color_t color);
    // Starts at the left, with a caret after the last character. The text has digits and points only.
    // A ninth digit pushes the others to the left
    void show_typed(const char *text, lv_color_t color);
    // The line under the digit that one step of the knob changes: 0 for 1 Hz, 1 for 10 Hz. -1: no line
    void show_step(int digit, lv_color_t color);

private:
    void change(const char *text, bool typed, lv_color_t color);
    void redraw_changed(const char *text);
    void redraw_columns(int left, int right);
    int advance(char character) const;
    int width(const char *text, size_t length) const;
    int typed_left(const char *text) const;
    float caret_x(const char *text) const;
    Rect step_line(int digit) const;
    void draw(Painter &painter) const override;

    DigitFont font_ = DigitFont::Main;
    float left_ = 0, top_ = 0;
    int left_px_ = 0;  // Of the first digit in 88.888.888
    char text_[kMaxLength + 1] = {};
    bool typed_ = false;
    lv_color_t color_ = {};
    int step_digit_ = -1;
    lv_color_t step_color_ = {};
};

}  // namespace ui

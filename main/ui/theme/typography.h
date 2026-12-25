// Fonts and text measuring. Sizes are the logical sizes of the design.
#pragma once

#include <cstddef>
#include <cstdint>

#include "lvgl.h"

namespace ui {

enum class TextSize : uint8_t { k16 = 16, k18 = 18, k20 = 20, k22 = 22, k24 = 24, k26 = 26, k28 = 28, k40 = 40 };
enum class Weight : uint8_t { Bold, Medium };  // Medium exists only in size 16, for grey notes
enum class DigitFont : uint8_t { Main, Second };

inline constexpr float kCapitalHeight = 0.711f;  // Share of the text size

const lv_font_t *font(TextSize size, Weight weight = Weight::Bold);
const lv_font_t *digit_font(DigitFont which);

// Reads one UTF-8 character and moves text past it. Returns 0 at the end.
uint32_t next_character(const char *&text);

// Exact width of a character in pixels, with kerning to the next one. LVGL rounds this to whole pixels.
float advance_px(const lv_font_t *font, uint32_t character, uint32_t next);

// Width in logical units
float text_width(const char *text, TextSize size, Weight weight = Weight::Bold);

// The largest of the given sizes that fits, or the last one
TextSize fitting_size(const char *text, float width, const TextSize *sizes, size_t count);

// Copies text to out, cut and ended with "…" if it is wider than width
void fit_text(const char *text, float width, TextSize size, char *out, size_t out_size);

// Top of an LVGL label, in pixels, that puts the middle of its capitals at the logical position y
int label_top_px(float y, TextSize size, Weight weight = Weight::Bold);

}  // namespace ui

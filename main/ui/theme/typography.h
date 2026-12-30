// Fonts and text measuring. Sizes are the logical sizes of the design.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "lvgl.h"

namespace ui {

enum class TextSize : uint8_t { k16 = 16, k18 = 18, k20 = 20, k22 = 22, k24 = 24, k26 = 26, k28 = 28, k32 = 32, k40 = 40 };
// Medium exists only in 16 and 18, for notes in the settings, and in 40 with the characters of the clock.
// Wide has broader letters, in 16 to 32, for the words on keys and lamps and for their values. 26 and 32 exist only in it.
// 32 is a little narrower than the others, for the large keys of a strip
enum class Weight : uint8_t { Bold, Medium, Wide };
// Top and Small are for the frequency in the top panel
enum class DigitFont : uint8_t { Main, Second, Top, Small };

struct Letters {
    TextSize size;
    Weight weight;

    bool operator==(const Letters &) const = default;
};

// The values are the codes in the font. The gear exists only in 28 and 32, all others only in 24
enum class Symbol : uint16_t {
    Lock = 0xE000,
    Gear = 0xE010,
    MainScreen,
    Meters,
    Display,
    Antennas,
    Cw,
    Audio,
    Macros,
    Cat,
};
enum class SymbolSize : uint8_t { k24 = 24, k28 = 28, k32 = 32 };

inline constexpr float kCapitalHeight = 0.74f;  // Share of the text size
inline constexpr float kSymbolCenter = 0.365f;  // Above the baseline, share of the symbol size

const lv_font_t *font(TextSize size, Weight weight = Weight::Bold);
const lv_font_t *digit_font(DigitFont which);
const lv_font_t *symbol_font(SymbolSize size);

// Reads one UTF-8 character and moves text past it. Returns 0 at the end.
uint32_t next_character(const char *&text);

// Where the character before or after this place in a text starts, in bytes. Not past the start or the end.
int index_before(const char *text, int index);
int index_after(const char *text, int index);

// Exact width of a character in pixels, with kerning to the next one. LVGL rounds this to whole pixels.
float advance_px(const lv_font_t *font, uint32_t character, uint32_t next);

// Width in logical units
float text_width(const char *text, TextSize size, Weight weight = Weight::Bold);

// The largest of the given sizes that fits, or the last one
TextSize fitting_size(const char *text, float width, const TextSize *sizes, size_t count, Weight weight = Weight::Bold);

// The wide letters in the first size when they fit. Else the narrow ones, which take less room in this size than the wide
// ones in the next: in the largest size that fits, or the last one
Letters fitting_letters(const char *text, float width, std::span<const TextSize> sizes);

// Copies text to out, cut and ended with "…" if it is wider than width
void fit_text(const char *text, float width, TextSize size, char *out, size_t out_size, Weight weight = Weight::Bold);

}  // namespace ui

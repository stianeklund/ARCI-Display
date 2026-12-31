// The drawing kit of the design, on top of LVGL. It takes logical screen positions, so a formula from the
// mockup can be used unchanged. Nothing is created for parts outside the area LVGL is redrawing.
#pragma once

#include "lvgl.h"
#include "theme/palette.h"
#include "theme/screen_size.h"
#include "theme/shape_mask.h"
#include "theme/typography.h"

namespace ui {

enum class Align : uint8_t { Left, Center, Right };

struct TextStyle {
    TextSize size = TextSize::k18;
    lv_color_t color = color::kValue;
    Align align = Align::Left;
    Weight weight = Weight::Bold;
};

class Painter {
public:
    explicit Painter(lv_layer_t *layer) : layer_(layer) {}

    void rect(const Rect &rect, lv_color_t color);
    void rect_px(const lv_area_t &area, lv_color_t color);
    void frame(const Rect &rect, lv_color_t color, float thickness = 2);

    // y is the vertical center of the capitals
    void text(const char *text, float x, float y, const TextStyle &style);

    // One frequency digit at pixel coordinates. baseline is the baseline
    void digit_px(char digit, int left_px, int baseline_px, DigitFont font, lv_color_t color);

    // Centered on x and y
    void symbol(Symbol symbol, float x, float y, SymbolSize size, lv_color_t color);

    void mask(const ShapeMask &mask, lv_color_t color);

    const lv_area_t &clip() const { return layer_->_clip_area; }
    bool visible(const lv_area_t &area) const;

private:
    void letter(uint32_t character, const lv_font_t *font, int left, int baseline, lv_color_t color);

    lv_layer_t *layer_;
};

}  // namespace ui

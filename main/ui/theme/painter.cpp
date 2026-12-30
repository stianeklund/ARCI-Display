#include "theme/painter.h"

namespace ui {

bool Painter::visible(const lv_area_t &area) const {
    const lv_area_t &clip = layer_->_clip_area;
    return area.x1 <= area.x2 && area.y1 <= area.y2 && area.x1 <= clip.x2 && area.x2 >= clip.x1 && area.y1 <= clip.y2 &&
           area.y2 >= clip.y1;
}

void Painter::rect(const Rect &rect, lv_color_t color) {
    const lv_area_t area = to_px(rect);
    if (!visible(area)) return;
    lv_draw_fill_dsc_t fill;
    lv_draw_fill_dsc_init(&fill);
    fill.color = color;
    lv_draw_fill(layer_, &fill, &area);
}

void Painter::frame(const Rect &r, lv_color_t color, float t) {
    rect({r.x, r.y, r.w, t}, color);
    rect({r.x, r.y + r.h - t, r.w, t}, color);
    rect({r.x, r.y, t, r.h}, color);
    rect({r.x + r.w - t, r.y, t, r.h}, color);
}

void Painter::letter(uint32_t character, const lv_font_t *font, int left, int baseline, lv_color_t color) {
    lv_font_glyph_dsc_t glyph;
    if (!lv_font_get_glyph_dsc(font, &glyph, character, 0) || glyph.box_w == 0) return;
    const int top = baseline - glyph.box_h - glyph.ofs_y;
    if (!visible({left + glyph.ofs_x, top, left + glyph.ofs_x + glyph.box_w - 1, top + glyph.box_h - 1})) return;
    lv_draw_letter_dsc_t letter;
    lv_draw_letter_dsc_init(&letter);
    letter.font = font;
    letter.color = color;
    letter.unicode = character;
    // LVGL wants the middle of the letter on the baseline
    const lv_point_t point = {left + glyph.adv_w / 2, baseline};
    lv_draw_letter(layer_, &letter, &point);
}

// Every letter is rounded to a pixel by itself, so the total width stays right within half a pixel
void Painter::text(const char *text, float x, float y, const TextStyle &style) {
    const lv_font_t *face = font(style.size, style.weight);
    const int baseline = px(y + static_cast<float>(style.size) * kCapitalHeight / 2);
    const lv_area_t &clip = layer_->_clip_area;
    if (baseline + face->base_line < clip.y1 || baseline - face->line_height > clip.y2) return;
    float at = x * kScale;
    if (style.align != Align::Left) {
        at -= text_width(text, style.size, style.weight) * kScale / (style.align == Align::Center ? 2 : 1);
    }
    for (uint32_t character = next_character(text); character != 0;) {
        const uint32_t next = next_character(text);
        letter(character, face, floor_px(at + 0.5f), baseline, style.color);
        at += advance_px(face, character, next);
        character = next;
    }
}

void Painter::digit(char digit, float cell_x, float cell_width, float bottom, DigitFont which, lv_color_t color) {
    const lv_font_t *face = digit_font(which);
    const float width = lv_font_get_glyph_width(face, digit, 0);
    letter(digit, face, floor_px((cell_x + cell_width / 2) * kScale - width / 2 + 0.5f), px(bottom), color);
}

void Painter::symbol(Symbol symbol, float x, float y, SymbolSize size, lv_color_t color) {
    const lv_font_t *face = symbol_font(size);
    const auto character = static_cast<uint32_t>(symbol);
    const int baseline = px(y) + px(static_cast<float>(size) * kSymbolCenter);
    letter(character, face, floor_px(x * kScale - advance_px(face, character, 0) / 2 + 0.5f), baseline, color);
}

void Painter::mask(const ShapeMask &mask, lv_color_t color) {
    if (mask.empty() || !visible(mask.area())) return;
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.src = mask.image();
    image.recolor = color;
    image.recolor_opa = LV_OPA_COVER;
    lv_draw_image(layer_, &image, &mask.area());
}

}  // namespace ui

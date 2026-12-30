#include "theme/typography.h"

#include <cstring>

#include "theme/fonts/fonts.h"
#include "theme/screen_size.h"

namespace ui {
namespace {

// The position of a character in the tables of a font made by lv_font_conv, or 0
uint32_t glyph_id(const lv_font_fmt_txt_dsc_t &tables, uint32_t character) {
    for (int i = 0; i < tables.cmap_num; i++) {
        const lv_font_fmt_txt_cmap_t &map = tables.cmaps[i];
        if (character < map.range_start || character >= map.range_start + map.range_length) continue;
        const uint32_t offset = character - map.range_start;
        if (map.type == LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY) return map.glyph_id_start + offset;
        if (map.type == LV_FONT_FMT_TXT_CMAP_SPARSE_TINY) {
            for (int n = 0; n < map.list_length; n++) {
                if (map.unicode_list[n] == offset) return map.glyph_id_start + n;
            }
        }
    }
    return 0;
}

// The length without a last character that is not complete. Antenna names can be cut there by their size in bytes.
size_t whole_characters(const char *text, size_t length) {
    if (length == 0) return 0;
    const size_t present = length - index_before(text, static_cast<int>(length));
    const auto first = static_cast<uint8_t>(text[length - present]);
    const size_t needed = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : first >= 0xC0 ? 2 : 1;
    return present < needed ? length - present : length;
}

const lv_font_t *wide_font(TextSize size) {
    switch (size) {
        case TextSize::k16: return &UI_FONT_WIDE_16;
        case TextSize::k18: return &UI_FONT_WIDE_18;
        case TextSize::k20: return &UI_FONT_WIDE_20;
        case TextSize::k22: return &UI_FONT_WIDE_22;
        case TextSize::k24: return &UI_FONT_WIDE_24;
        case TextSize::k26: return &UI_FONT_WIDE_26;
        case TextSize::k32: return &UI_FONT_KEYS_32;
        case TextSize::k28:
        case TextSize::k40: break;
    }
    return &UI_FONT_WIDE_28;
}

}  // namespace

const lv_font_t *font(TextSize size, Weight weight) {
    if (weight == Weight::Medium) {
        if (size == TextSize::k40) return &UI_FONT_CLOCK;
        return size == TextSize::k18 ? &UI_FONT_MEDIUM_18 : &UI_FONT_MEDIUM_16;
    }
    if (weight == Weight::Wide) return wide_font(size);
    switch (size) {
        case TextSize::k16: return &UI_FONT_BOLD_16;
        case TextSize::k18: return &UI_FONT_BOLD_18;
        case TextSize::k20: return &UI_FONT_BOLD_20;
        case TextSize::k22: return &UI_FONT_BOLD_22;
        case TextSize::k24: return &UI_FONT_BOLD_24;
        case TextSize::k26:
        case TextSize::k28:
        case TextSize::k32: return &UI_FONT_BOLD_28;
        case TextSize::k40: return &UI_FONT_BOLD_40;
    }
    return &UI_FONT_BOLD_16;
}

const lv_font_t *digit_font(DigitFont which) {
    switch (which) {
        case DigitFont::Second: return &UI_FONT_FREQUENCY_SECOND;
        case DigitFont::Top: return &UI_FONT_FREQUENCY_TOP;
        case DigitFont::Small: return &UI_FONT_FREQUENCY_SMALL;
        case DigitFont::Main: break;
    }
    return &UI_FONT_FREQUENCY_MAIN;
}

const lv_font_t *symbol_font(SymbolSize size) {
    switch (size) {
        case SymbolSize::k24: return &UI_FONT_SYMBOLS_24;
        case SymbolSize::k28: return &UI_FONT_SYMBOLS_28;
        case SymbolSize::k32: return &UI_FONT_SYMBOLS_32;
    }
    return &UI_FONT_SYMBOLS_24;
}

uint32_t next_character(const char *&text) {
    const auto first = static_cast<uint8_t>(*text);
    if (first == 0) return 0;
    text++;
    if (first < 0x80) return first;
    int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : 1;
    uint32_t character = first & (0x3F >> more);
    for (; more > 0 && (*text & 0xC0) == 0x80; more--) character = character << 6 | (*text++ & 0x3F);
    return character;
}

int index_before(const char *text, int index) {
    while (index > 0 && (text[--index] & 0xC0) == 0x80) {}
    return index;
}

int index_after(const char *text, int index) {
    const char *at = text + index;
    next_character(at);
    return static_cast<int>(at - text);
}

float advance_px(const lv_font_t *font, uint32_t character, uint32_t next) {
    const auto &tables = *static_cast<const lv_font_fmt_txt_dsc_t *>(font->dsc);
    const uint32_t id = glyph_id(tables, character);
    if (id == 0) return static_cast<float>(lv_font_get_glyph_width(font, character, next));
    float width = tables.glyph_dsc[id].adv_w;  // 1/16 pixels
    const uint32_t next_id = next != 0 ? glyph_id(tables, next) : 0;
    if (next_id != 0 && tables.kern_dsc != nullptr && tables.kern_classes) {
        const auto &kern = *static_cast<const lv_font_fmt_txt_kern_classes_t *>(tables.kern_dsc);
        const int left = kern.left_class_mapping[id];
        const int right = kern.right_class_mapping[next_id];
        if (left > 0 && right > 0) {
            width += kern.class_pair_values[(left - 1) * kern.right_class_cnt + right - 1] * tables.kern_scale / 16.0f;
        }
    }
    return width / 16.0f;
}

float text_width(const char *text, TextSize size, Weight weight) {
    const lv_font_t *face = font(size, weight);
    float width = 0;
    for (uint32_t character = next_character(text); character != 0;) {
        const uint32_t next = next_character(text);
        width += advance_px(face, character, next);
        character = next;
    }
    return width / kScale;
}

TextSize fitting_size(const char *text, float width, const TextSize *sizes, size_t count, Weight weight) {
    for (size_t i = 0; i + 1 < count; i++) {
        if (text_width(text, sizes[i], weight) <= width) return sizes[i];
    }
    return sizes[count - 1];
}

Letters fitting_letters(const char *text, float width, std::span<const TextSize> sizes) {
    if (text_width(text, sizes.front(), Weight::Wide) <= width) return {sizes.front(), Weight::Wide};
    return {fitting_size(text, width, sizes.data(), sizes.size()), Weight::Bold};
}

void fit_text(const char *text, float width, TextSize size, char *out, size_t out_size, Weight weight) {
    static constexpr char kEllipsis[] = "\xE2\x80\xA6";
    if (out_size < sizeof kEllipsis + 1) return;
    const size_t copied = strnlen(text, out_size - sizeof kEllipsis);
    const size_t length = whole_characters(text, copied);
    std::memcpy(out, text, length);
    out[length] = 0;
    if (text[copied] == 0 && text_width(out, size, weight) <= width) return;
    char *end = out + length;
    std::memcpy(end, kEllipsis, sizeof kEllipsis);
    while (text_width(out, size, weight) > width && end > out) {
        end = out + index_before(out, static_cast<int>(end - out));
        std::memcpy(end, kEllipsis, sizeof kEllipsis);
    }
}

}  // namespace ui

// fonts   checks the font files and the text measuring that depends on their tables
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "main_screen/top_layout.h"
#include "screen.h"
#include "theme/screen_size.h"
#include "theme/typography.h"

using namespace ui;

static int failures = 0;

[[gnu::format(printf, 2, 3)]] static void check(bool ok, const char *format, ...) {
    if (ok) return;
    failures++;
    va_list values;
    va_start(values, format);
    std::vprintf(format, values);
    va_end(values);
    std::putchar('\n');
}

struct TextFont {
    TextSize size;
    Weight weight;
    bool names;  // Can show antenna names, so it has the Latin-1 letters
};
static constexpr TextFont kTextFonts[] = {
    {TextSize::k16, Weight::Bold, true}, {TextSize::k18, Weight::Bold, true},    {TextSize::k20, Weight::Bold, true},
    {TextSize::k22, Weight::Bold, true}, {TextSize::k24, Weight::Bold, true},
    {TextSize::k28, Weight::Bold, true}, {TextSize::k40, Weight::Bold, false}, {TextSize::k16, Weight::Medium, false},
    {TextSize::k18, Weight::Medium, false},
    {TextSize::k16, Weight::Wide, true}, {TextSize::k18, Weight::Wide, true}, {TextSize::k20, Weight::Wide, true},
    {TextSize::k22, Weight::Wide, true}, {TextSize::k24, Weight::Wide, true}, {TextSize::k26, Weight::Wide, true},
    {TextSize::k28, Weight::Wide, true}, {TextSize::k32, Weight::Wide, true},
};

static constexpr char kDesignText[] =
    " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~°–—…−∞";
static constexpr char kNameLetters[] = "ÀÁÂÃÄÅÆÇÈÉÊËÌÍÎÏÐÑÒÓÔÕÖØÙÚÛÜÝÞßàáâãäåæçèéêëìíîïðñòóôõöøùúûüýþÿ";

static bool in_font(const lv_font_t *face, uint32_t character) {
    lv_font_glyph_dsc_t glyph;
    return lv_font_get_glyph_dsc(face, &glyph, character, 0) && !glyph.is_placeholder;
}

static void check_letters(const lv_font_t *face, const char *letters, int size) {
    while (const uint32_t character = next_character(letters)) {
        lv_font_glyph_dsc_t glyph;
        const bool found = lv_font_get_glyph_dsc(face, &glyph, character, 0) && !glyph.is_placeholder;
        check(found, "size %d: U+%04X is missing", size, static_cast<unsigned>(character));
        if (!found) continue;
        // Painter::text skips a line of text by these limits
        check(glyph.ofs_y >= -face->base_line, "size %d: U+%04X reaches below the line", size,
              static_cast<unsigned>(character));
        check(glyph.box_h + glyph.ofs_y <= face->line_height, "size %d: U+%04X reaches above the line", size,
              static_cast<unsigned>(character));
    }
}

// LVGL rounds the same width to whole pixels, so every pair must agree with it within half a pixel
static void check_widths(const lv_font_t *face, const char *letters, int size) {
    int kerned = 0;
    for (const char *left = letters; const uint32_t character = next_character(left);) {
        const float alone = advance_px(face, character, 0);
        for (const char *right = letters; const uint32_t next = next_character(right);) {
            const float exact = advance_px(face, character, next);
            const int rounded = lv_font_get_glyph_width(face, character, next);
            if (exact != alone) kerned++;
            check(std::fabs(exact - static_cast<float>(rounded)) <= 0.57f, "size %d: U+%04X U+%04X is %.3f, LVGL has %d", size,
                  static_cast<unsigned>(character), static_cast<unsigned>(next), exact, rounded);
        }
    }
    check(kerned > 0, "size %d: no kerning", size);
    std::printf("size %d: %d kerned pairs\n", size, kerned);
}

// An accent does not change the width of the letter or the space to the next one
static void check_accents(const lv_font_t *face, int size) {
    static constexpr struct { uint32_t accented, plain; } kSame[] = {{0xC5, 'A'}, {0xC4, 'A'}, {0xD6, 'O'}, {0xE5, 'a'}, {0xF6, 'o'}};
    for (const auto &letter : kSame) {
        for (const char *next = "TVWYvwy.,o"; *next; next++) {
            const float ours = advance_px(face, letter.accented, *next), plain = advance_px(face, letter.plain, *next);
            check(std::fabs(ours - plain) < 0.1f, "size %d: U+%04X before %c is %.3f, without accent %.3f", size,
                  static_cast<unsigned>(letter.accented), *next, ours, plain);
        }
    }
}

static bool valid_utf8(const char *text) {
    while (*text) {
        const auto first = static_cast<uint8_t>(*text++);
        int more = first < 0x80 ? 0 : first >= 0xC2 && first < 0xE0 ? 1 : first >= 0xE0 && first < 0xF0 ? 2 : -1;
        if (more < 0) return false;
        for (; more > 0; more--) if ((*text++ & 0xC0) != 0x80) return false;
    }
    return true;
}

// Every width and every buffer size: valid text, not too wide, and the start of the name
static void check_fit(const char *name, TextSize size) {
    static constexpr char kEllipsis[] = "…";
    const float full = text_width(name, size);
    for (size_t room = 8; room <= 64; room++) {
        for (float width = 20; width < full + 10; width += 3) {
            char out[64];
            fit_text(name, width, size, out, room);
            const size_t length = std::strlen(out);
            check(length < room, "\"%s\" in %zu bytes: %zu are used", name, room, length + 1);
            check(valid_utf8(out), "\"%s\" in %zu bytes, width %.0f: broken character", name, room, width);
            check(text_width(out, size) <= width, "\"%s\" is wider than %.0f", out, width);
            if (full <= width && room > std::strlen(name) + sizeof kEllipsis) {
                check(std::strcmp(out, name) == 0, "\"%s\" fits but became \"%s\"", name, out);
            } else if (std::strcmp(out, name) != 0) {
                const size_t kept = length - (sizeof kEllipsis - 1);
                check(length >= sizeof kEllipsis - 1 && std::strcmp(out + kept, kEllipsis) == 0 &&
                          std::strncmp(out, name, kept) == 0,
                      "\"%s\" became \"%s\"", name, out);
            }
        }
    }
}

// A name gets the wide letters first, then the narrow ones, and the size only falls when these do not fit either
static void check_letter_choice(const char *name) {
    static constexpr TextSize kSizes[] = {TextSize::k20, TextSize::k18, TextSize::k16};
    const float wide = text_width(name, TextSize::k20, Weight::Wide);
    check(fitting_letters(name, wide, kSizes) == Letters{TextSize::k20, Weight::Wide}, "\"%s\" is not wide", name);
    float room = wide;
    for (const TextSize size : kSizes) {
        const float narrow = text_width(name, size);
        check(narrow < room, "\"%s\" is not narrower in size %d", name, static_cast<int>(size));
        for (const float width : {narrow, (narrow + room) / 2}) {
            check(fitting_letters(name, width, kSizes) == Letters{size, Weight::Bold}, "\"%s\" in %.1f is not narrow %d", name,
                  width, static_cast<int>(size));
        }
        room = narrow;
    }
    check(fitting_letters(name, 1, kSizes) == Letters{TextSize::k16, Weight::Bold}, "\"%s\" has no last size", name);
}

// The clock changes every second, so no digit may move the ones beside it
static void check_clock() {
    using namespace top_layout;
    const lv_font_t *face = font(kClockSize, kClockWeight);
    for (const char character : {'-', ':', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9'}) {
        check(in_font(face, character), "clock font: %c is missing", character);
    }
    const float wanted = text_width("00:00:00", kClockSize, kClockWeight);
    check(wanted <= kClockWidth, "the clock is %.1f wide, there is room for %.1f", wanted, kClockWidth);
    for (int second = 0; second < 24 * 60 * 60; second++) {
        char text[16];
        std::snprintf(text, sizeof text, "%02d:%02d:%02d", second / 3600, second / 60 % 60, second % 60);
        const float width = text_width(text, kClockSize, kClockWeight);
        check(width == wanted, "the clock is %.3f wide at %s, else %.3f", width, text, wanted);
    }
}

// Every symbol is in the font of its size, inside its square and in the middle of it within a pixel
static void check_symbols() {
    static constexpr struct { Symbol symbol; SymbolSize size; } kUsed[] = {
        {Symbol::Lock, SymbolSize::k24},     {Symbol::MainScreen, SymbolSize::k24}, {Symbol::Meters, SymbolSize::k24},
        {Symbol::Display, SymbolSize::k24},  {Symbol::Antennas, SymbolSize::k24},   {Symbol::Cw, SymbolSize::k24},
        {Symbol::Audio, SymbolSize::k24},    {Symbol::Macros, SymbolSize::k24},     {Symbol::Cat, SymbolSize::k24},
        {Symbol::Gear, SymbolSize::k28},     {Symbol::Gear, SymbolSize::k32},
    };
    for (const auto &used : kUsed) {
        const auto code = static_cast<unsigned>(used.symbol);
        const int size = static_cast<int>(used.size), side = px(static_cast<float>(size));
        lv_font_glyph_dsc_t glyph;
        const bool found = lv_font_get_glyph_dsc(symbol_font(used.size), &glyph, code, 0) && !glyph.is_placeholder;
        check(found && glyph.box_w > 0, "symbols %d: U+%04X is missing", size, code);
        if (!found) continue;
        check(glyph.box_w <= side && glyph.box_h <= side, "symbols %d: U+%04X is larger than its square", size, code);
        const float beside = glyph.ofs_x + glyph.box_w / 2.0f - advance_px(symbol_font(used.size), code, 0) / 2;
        const float above = glyph.ofs_y + glyph.box_h / 2.0f - px(static_cast<float>(size) * kSymbolCenter);
        check(std::fabs(beside) <= 1 && std::fabs(above) <= 1, "symbols %d: U+%04X is %.2f, %.2f beside its middle", size,
              code, beside, above);
    }
}

int main() {
    start_display();

    for (const TextFont &text_font : kTextFonts) {
        const lv_font_t *face = font(text_font.size, text_font.weight);
        const int size = static_cast<int>(text_font.size);
        char letters[sizeof kDesignText + sizeof kNameLetters];
        std::snprintf(letters, sizeof letters, "%s%s", kDesignText, text_font.names ? kNameLetters : "");
        check_letters(face, letters, size);
        check_widths(face, letters, size);
        if (text_font.names) check_accents(face, size);
    }
    for (const DigitFont which : {DigitFont::Main, DigitFont::Second, DigitFont::Top, DigitFont::Small}) {
        const int width = lv_font_get_glyph_width(digit_font(which), '0', 0);
        for (char digit = '0'; digit <= '9'; digit++) {
            check(in_font(digit_font(which), digit), "frequency font: %c is missing", digit);
        }
        check(width > 0, "frequency font: 0 has no width");
    }
    check_clock();
    check_symbols();

    for (const char *name : {"Blåbærøya loop ÆØÅ", "ÅÆØåæø", "Dipol 80 m", "Übergroße Antenne à côté"}) {
        for (const TextFont &text_font : kTextFonts) {
            if (text_font.names) check_fit(name, text_font.size);
        }
    }

    for (const char *name : {"CQ CONTEST", "40M FT8", "Kortbølge Østfold"}) check_letter_choice(name);

    // A name that was already cut inside its last letter
    const char *rest = "\xC3";
    check(next_character(rest) != 0 && *rest == 0, "a cut letter is read past the end of the text");
    char out[40];
    fit_text("Sm\xC3", 200, TextSize::k28, out, sizeof out);
    check(std::strcmp(out, "Sm") == 0, "a cut last letter is kept");

    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}

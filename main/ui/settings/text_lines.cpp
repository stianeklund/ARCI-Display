#include "settings/text_lines.h"

#include <cstring>

namespace ui {

TextLines split_lines(const char *text, float width, TextSize size, Weight weight) {
    TextLines lines;
    constexpr size_t kSize = sizeof lines.text[0];
    lines.count = 1;
    const char *second = nullptr;
    if (text_width(text, size, weight) > width) {
        for (const char *space = std::strchr(text, ' '); space != nullptr; space = std::strchr(space + 1, ' ')) {
            const size_t length = space - text;
            if (length == 0) continue;
            if (length >= kSize) break;
            char line[kSize] = {};
            std::memcpy(line, text, length);
            if (text_width(line, size, weight) > width) break;
            std::memcpy(lines.text[0], line, kSize);
            second = space + 1;
        }
    }
    if (second != nullptr) {
        lines.count = 2;
        fit_text(second, width, size, lines.text[1], kSize, weight);
    } else {
        fit_text(text, width, size, lines.text[0], kSize, weight);
    }
    return lines;
}

}  // namespace ui

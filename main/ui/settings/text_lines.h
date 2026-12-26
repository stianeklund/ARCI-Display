// A text in at most two lines, broken at a space.
#pragma once

#include "theme/typography.h"

namespace ui {

struct TextLines {
    char text[2][48] = {};
    int count = 0;
};

// The second line is cut when it is still too wide, and the first one when there is no space to break at
TextLines split_lines(const char *text, float width, TextSize size, Weight weight = Weight::Bold);

}  // namespace ui

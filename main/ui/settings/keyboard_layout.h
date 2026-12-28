// The grid that the keyboards of the editors share: twelve units wide and four rows, in the lower half of a page.
#pragma once

#include "theme/screen_size.h"

namespace ui::keyboard_layout {

inline constexpr float kMargin = 16, kGap = 6;
inline constexpr float kTop = 204, kRowPitch = 67.5f;
inline constexpr int kRows = 4;
inline constexpr float kUnit = (kWidth - 2 * kMargin + kGap) / 12;
// What a keyboard covers
inline constexpr Rect kArea = {kMargin - kGap / 2, kTop - kGap / 2, 12 * kUnit, kRows * kRowPitch};

constexpr Rect face(int row, int column, int units = 1) {
    return {kMargin + column * kUnit, kTop + row * kRowPitch, units * kUnit - kGap, kRowPitch - kGap};
}

// No gaps between the areas, so no touch is lost
constexpr Rect touch_area(const Rect &face) {
    return {face.x - kGap / 2, face.y - kGap / 2, face.w + kGap, face.h + kGap};
}

}  // namespace ui::keyboard_layout

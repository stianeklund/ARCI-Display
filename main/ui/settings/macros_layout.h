// Where the parts of the macros page are, in logical units. Touch areas reach 4 outside the content on every side
#pragma once

#include "settings/layout.h"

namespace ui::macros_layout {

using settings_layout::kContentWidth;
using settings_layout::kContentX;

inline constexpr float kReach = 4;
inline constexpr float kBarY = settings_layout::kHeaderHeight, kBarHeight = 44;
inline constexpr float kBottom = kHeight - 8;
inline constexpr float kRight = kContentX + kContentWidth;

inline constexpr Rect kBarArea = {kContentX - kReach, kBarY - kReach, kContentWidth + 2 * kReach, kBarHeight + 2 * kReach};
inline constexpr Rect kBodyArea = {kBarArea.x, kBarArea.y + kBarArea.h, kBarArea.w, kHeight - kBarArea.y - kBarArea.h};

inline constexpr float kGap = 8;  // Between the two columns

}  // namespace ui::macros_layout

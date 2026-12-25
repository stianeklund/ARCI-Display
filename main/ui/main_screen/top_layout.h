// Measurements shared by the parts of the top panel, in logical units: meters, filter, and the right-hand column.
#pragma once

#include "main_screen/layout.h"

namespace ui::top_layout {

using main_layout::kMargin;

inline constexpr float kGap = 28;
inline constexpr float kMetersWidth = kWide ? 366 : 340;
inline constexpr float kFilterX = kMargin + kMetersWidth + kGap;
inline constexpr float kFilterWidth = kWide ? 176 : 160;
inline constexpr float kRightX = kFilterX + kFilterWidth + kGap;
inline constexpr float kRightEdge = kWidth - kMargin;
inline constexpr float kRightWidth = kRightEdge - kRightX;
inline constexpr float kRuleY = 98;  // The line between the values and the function words

}  // namespace ui::top_layout

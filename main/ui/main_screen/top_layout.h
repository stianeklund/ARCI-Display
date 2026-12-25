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
inline constexpr float kClockWidth = 90;
inline constexpr float kGearX = kRightEdge - 22;

// With one large meter the panel has two halves
namespace half {
inline constexpr float kGap = 16;  // On both sides of the line in the middle
inline constexpr float kRightX = ui::kWidth / 2 + kGap;
inline constexpr float kWidth = kRightEdge - kRightX;  // Of each half
inline constexpr float kGearX = ui::kWidth / 2 - kGap - 22;
inline constexpr float kMeterY = 71, kMeterHeight = 18, kMeterNameWidth = 42;
inline constexpr float kScaleY = 59;  // Above the meter
inline constexpr float kShapeY = kWide ? 43 + 1 / 3.0f : 43, kShapeHeight = 32;  // The filter, on whole pixels
inline constexpr Rect kArea = {ui::kWidth / 2, 0, ui::kWidth / 2, kRuleY - 1};  // The right half
}  // namespace half

}  // namespace ui::top_layout

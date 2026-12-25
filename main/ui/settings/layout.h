// Measurements shared by the settings, in logical units
#pragma once

#include "theme/screen_size.h"

namespace ui::settings_layout {

inline constexpr float kMenuWidth = 212;
inline constexpr float kHeaderHeight = 56;
inline constexpr float kTitleY = 28;
inline constexpr float kContentX = kMenuWidth + 20;
inline constexpr float kContentWidth = kWidth - kContentX - 16;
inline constexpr float kRowsY = 52;
inline constexpr float kLineHeight = 1.4f;  // One pixel on the Sunton, two on the 1280 board

// All controls end at the right edge and share one grid: two units wide, or three for long texts
inline constexpr float kUnit = kWide ? 120 : 116;
inline constexpr float kKeyGap = 4;

}  // namespace ui::settings_layout

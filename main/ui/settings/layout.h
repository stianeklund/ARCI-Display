// Measurements shared by the settings, in logical units
#pragma once

#include "theme/screen_size.h"

namespace ui::settings_layout {

inline constexpr float kMenuWidth = 212;
inline constexpr float kHeaderHeight = 56;
inline constexpr float kTitleY = 28;
inline constexpr float kContentX = kMenuWidth + 20;
inline constexpr float kContentWidth = kWidth - kContentX - 16;
// The two columns: their headings, then their rows
inline constexpr float kColumnGap = 16, kColumnWidth = (kContentWidth - kColumnGap) / 2;
inline constexpr float kHeadingY = 60, kFirstRowY = 72, kRowPitch = 58, kColumnRowHeight = 54;
inline constexpr float kTextInset = 12, kLineInset = 8, kLeastGap = 8;
// The editor of the chosen row, below a line
inline constexpr float kEditorLineY = 372, kEditorY = 374, kEditorHeight = 104;
// The rows of a page with a column of six or seven stand closer, so that they end above the editor
constexpr float row_pitch(int longest_column) { return longest_column > 6 ? 43 : longest_column > 5 ? 50 : kRowPitch; }
constexpr float row_height(float pitch) { return pitch - (kRowPitch - kColumnRowHeight); }
static_assert(kFirstRowY + 5 * row_pitch(6) + row_height(row_pitch(6)) <= kEditorLineY);
static_assert(kFirstRowY + 6 * row_pitch(7) + row_height(row_pitch(7)) <= kEditorLineY);
inline constexpr float kLineHeight = 1.4f;  // One pixel on the Sunton, two on the 1280 board

// All controls end at the right edge and share one grid: two units wide, or three for long texts
inline constexpr float kUnit = 127;
inline constexpr float kKeyGap = 4;

}  // namespace ui::settings_layout

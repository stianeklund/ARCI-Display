// Measurements shared by the parts of the main screen, in logical units. Most numbers are the ones of the mockup.
#pragma once

#include "main_screen/main_screen_choices.h"
#include "theme/screen_size.h"

namespace ui::main_layout {

inline constexpr float kMargin = 16;
inline constexpr float kTopPanelHeight = 168;
inline constexpr float kBottomRowY = 368;   // Also the top of every strip
inline constexpr float kKeyNamesY = 442;    // Names of F1 to F6
inline constexpr float kLowBottomRowY = 390;  // Without these names
inline constexpr float kTwoLineNamesY = 414;  // Pressed and held. Above them the bottom line instead of the row
inline constexpr float kBottomLineY = kBottomRowY + 23;  // Centre of its text
inline constexpr float kFirstLineY = 20;    // Centre of the first line of text in the top panel

// Touch areas are higher than what is seen
inline constexpr float kWordsTouchY = kTopPanelHeight - 43, kWordsTouchHeight = 54;  // Function words. The frequency starts below them
inline constexpr float kBottomTouchAbove = 2;
inline constexpr float kBottomTouchY = kBottomRowY - kBottomTouchAbove;
inline constexpr float kLineTouchBefore = 8, kLineTouchHeight = 52;  // Of the bottom line, left of and above its text
inline constexpr float kCoverY = kBottomRowY - kLineTouchBefore;  // What lies over the bottom of the screen takes the finger from here
static_assert(kCoverY <= kBottomTouchY);

// With the received sound below them, the frequencies stand small in one row, or in the top panel. The sound ends above
// every strip
inline constexpr float kRowDigitsBottom = 225;
// SPLIT, RIT and XIT, directly below the function words, when the frequencies are in the top panel
inline constexpr float kTopWordsY = 186;
inline constexpr float kSoundBottom = 365;
static_assert(kSoundBottom < kBottomRowY);

struct SoundArea {
    Rect area;
    float curve_height;  // At its top, the waterfall below
};

constexpr SoundArea sound_area(KeyNamesShown names, Waterfall waterfall = Waterfall::Small) {
    const bool words = names == KeyNamesShown::PressAndHold;  // SPLIT, RIT and XIT have a row above it
    const bool large = waterfall == Waterfall::Large;
    const float top = large ? (words ? 212 : kTopPanelHeight + 4) : (words ? 268 : 235);
    const float curve = (large ? 88 : words ? 42 : 62) / 1.5f;  // Whole pixels on the wide screen
    return {{kMargin, top, kWidth - 2 * kMargin, kSoundBottom - top}, curve};
}

// Nine columns shared by the function words and the bottom row, with a gap after the sixth
inline constexpr int kColumns = 9;
inline constexpr float kColumnGap = 16;     // The extra space after column 5
inline constexpr float kBarGap = 6;         // Between the bars of two neighbours
inline constexpr float kTriangleGap = 4;    // Between a name and its triangle
inline constexpr float kColumnPitch = (kWidth - 2 * kMargin - kColumnGap + kBarGap) / kColumns;
inline constexpr float kBarWidth = kColumnPitch - kBarGap;

constexpr float column_x(int column) {
    return kMargin - kBarGap / 2 + kColumnPitch * column + (column > 5 ? kColumnGap : 0);
}

}  // namespace ui::main_layout

// Measurements shared by the parts of the top panel, in logical units: meters, filter, and the right-hand column.
#pragma once

#include "main_screen/layout.h"
#include "theme/painter.h"
#include "theme/typography.h"

namespace ui::top_layout {

using main_layout::kMargin;

inline constexpr float kGap = 26;  // Between the meters, the filter and the right-hand column
inline constexpr float kRightEdge = kWidth - kMargin;
inline constexpr float kRuleY = main_layout::kTopPanelHeight - 42;  // The line between the values and the function words
inline constexpr TextSize kNameSize = TextSize::k22;  // Of the meters
inline constexpr TextSize kClockSize = TextSize::k40;
inline constexpr Weight kClockWeight = Weight::Medium;  // The digits of the frequency
inline constexpr float kClockWidth = 152;
inline constexpr float kClockStart = 52;  // From the left side of the receive mark, which is 44 wide
inline constexpr float kFilterWidth = kWide ? 200 : 160;

// Meters: a segment for each dot the radio reports. The pitch is a whole number of pixels, so that all are equal
inline constexpr int kSegments = 30;
inline constexpr float kMeterNameWidth = 48;

// The three meters. One large meter is as high
inline constexpr float kSegmentPitch = kWide ? 28 / 3.0f : 9;
inline constexpr float kMeterBarWidth = kSegmentPitch * kSegments;
inline constexpr float kMeterBarHeight = 22;  // Of the filter's curve too
inline constexpr float kMeterPitch = kWide ? 82 / 3.0f : 27;
inline constexpr float kFirstMeterY = kWide ? 76 / 3.0f : 25;
inline constexpr float kLastMeterY = kFirstMeterY + 2 * kMeterPitch;  // SWR, and the filter beside it
inline constexpr float kMeterBarX = kMargin + kMeterNameWidth;
inline constexpr float kMetersWidth = kMeterNameWidth + kMeterBarWidth;
inline constexpr float kUpperFiguresY = 12.5f;              // Center of the figures of S and PWR
inline constexpr float kLowerFiguresY = kWide ? 114 : 113;  // Of SWR

// Beside them
inline constexpr float kFilterX = kMargin + kMetersWidth + kGap;
inline constexpr float kRightX = kFilterX + kFilterWidth + kGap;
inline constexpr float kRightWidth = kRightEdge - kRightX;
inline constexpr float kClockX = kRightX + kClockStart;
inline constexpr SymbolSize kGearSize = SymbolSize::k28;
inline constexpr float kGearX = kRightEdge - static_cast<float>(kGearSize);
inline constexpr float kLevelsY = main_layout::kFirstLineY + 19;  // Of a turned value

// MUTE, only while the AF gain is 0
inline constexpr TextStyle kMuteStyle = {.size = TextSize::k20, .color = color::kOn, .align = Align::Right, .weight = Weight::Wide};
inline constexpr float kMuteY = 48;        // Below the clock, or below F-KEYS
inline constexpr float kMuteWidth = 70;
inline constexpr float kMuteBeforeGear = 14;

// With one large meter the panel has two halves. The large meter has the wider one
namespace half {
inline constexpr float kLargePitch = kWide ? 40 / 3.0f : 12;
inline constexpr float kPitch = kWide ? 34 / 3.0f : 11;     // Of ALC and SWR
inline constexpr float kShortPitch = kWide ? 26 / 3.0f : 8;  // Of two meters beside each other, with half the segments
inline constexpr float kLeftWidth = kLargePitch * kSegments;
inline constexpr float kWidth = kMeterNameWidth + kPitch * kSegments;  // Of the right half
inline constexpr float kRightX = kRightEdge - kWidth;
inline constexpr float kMiddleX = (kMargin + kLeftWidth + kRightX) / 2;  // The line between them
inline constexpr float kTopY = 6, kFootY = 114;  // Of all that is in the panel
inline constexpr float kMeterY = kFootY - kMeterBarHeight;
inline constexpr float kUpperMeterY = main_layout::kFirstLineY - kMeterBarHeight / 2;  // ALC, on the line of the clock
inline constexpr float kScaleY = kMeterY - 13;  // Center of the figures above the meters
inline constexpr float kClockX = kMargin + kClockStart;
inline constexpr SymbolSize kGearSize = SymbolSize::k32;
inline constexpr float kGearX = kMargin + kLeftWidth - static_cast<float>(kGearSize);
inline constexpr float kMacrosRight = kGearX - 26;  // The end of F-KEYS
// With the frequency at the top of this half, the rest has one row at its foot
inline constexpr float kRowY = kMeterY + kMeterBarHeight / 2;
inline constexpr float kRowFilterWidth = kWide ? 160 : 150;  // Of the name and the width of the filter, without a picture
inline constexpr float kRowPartX = kRightX + kRowFilterWidth + 12;  // What is left of the row beside them
// With one large meter a block stands beside the filter, at the right edge: the S meter of the last minute, or the
// last transmission. Each second of the minute is a bar of a whole number of pixels, so that all are equal
inline constexpr int kHistoryColumns = 60;
inline constexpr int kHistoryBarPx = kWide ? 5 : 3;
inline constexpr float kBesideWidth = kHistoryColumns * kHistoryBarPx / kScale;
inline constexpr float kBesideX = kRightEdge - kBesideWidth;
inline constexpr float kBesideGap = 14;  // On both sides of the line between the filter and the block
inline constexpr float kBesideLineX = kBesideX - kBesideGap - 1;
inline constexpr float kBesideFilterWidth = kBesideLineX - kBesideGap - kRightX;
// Short ALC or COMP at the left, short SWR at the right, both behind the longer name COMP
inline constexpr float kCompWidth = 60;
inline constexpr float kPairWidth = kCompWidth + kShortPitch * (kSegments / 2);
inline constexpr Rect kArea = {kMiddleX, 0, ui::kWidth - kMiddleX, kRuleY - 1};  // The right half
}  // namespace half

}  // namespace ui::top_layout

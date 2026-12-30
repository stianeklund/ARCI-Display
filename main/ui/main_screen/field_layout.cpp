#include "main_screen/field_layout.h"

#include <algorithm>

#include "main_screen/layout.h"
#include "main_screen/top_layout.h"

namespace ui {
namespace {

using namespace main_layout;
using Kind = FieldLayout::Kind;

// ---- Two frequencies below each other

// The main frequency has a place larger than its digits: they stand at its foot and end at its right
constexpr float kMainPlace = kWide ? 96 : 88;
constexpr float kMainHeight = digit_height(DigitFont::Main);
constexpr float kSecondHeight = digit_height(DigitFont::Second);
constexpr float kMarkSize = 56;
constexpr float kMarkGap = 18;
constexpr float kLineGap = kWide ? 26 : 24;
constexpr float kFrameSize = 44;
constexpr float kAboveStrip = 14;  // A strip opens over a low bottom row. It must not touch the frequencies

constexpr float kLeft =
    floor_px((kWidth - width_of_digits(kMainPlace) - kMarkGap - kMarkSize) / 2 + 0.5f);
constexpr float kDigitsRight = kLeft + width_of_digits(kMainPlace);
constexpr float kSecondLeft = kDigitsRight - frequency_width(DigitFont::Second);
constexpr float kMarkX = kDigitsRight + kMarkGap;
constexpr float kMarkCenter = kMarkX + kMarkSize / 2;

constexpr float kLineX = kLeft + 8;
constexpr float kAboveWords = 28;  // The line, when SPLIT, RIT and XIT have its place
constexpr float kNameWidth = kDigitsRight - kMargin - 150;

constexpr float kTouchY = kWordsTouchY + kWordsTouchHeight;
// Both make the area as high as in the mockup, although the panel is higher
constexpr float kTouchBelow = 24;
static_assert(kTouchBelow <= kLineGap);        // The second frequency does not answer
constexpr float kTouchHeightWithoutNames = 133;  // Here its upper edge does

FieldLayout tall_layout(KeyNamesShown names, float bottom) {
    const bool low_row = !names_at_bottom(names), words = names == KeyNamesShown::PressAndHold;
    constexpr float kTogether = kMainPlace + kLineGap + kSecondHeight;
    const float centered = floor_px((kTopPanelHeight + bottom - kTogether) / 2 + 0.5f);
    const float main_y = low_row ? std::min(centered, kBottomRowY - kAboveStrip - kTogether) : centered;
    const float foot = main_y + kMainPlace;  // Of the main frequency
    const float second_y = foot + kLineGap;
    const float second_center = second_y + kSecondHeight / 2;
    const float line_x = words ? kMargin : kLineX;
    const float touch_height = low_row ? kTouchHeightWithoutNames : foot + kTouchBelow - kTouchY;
    const FieldLine line = {{line_x, second_center - (words ? kAboveWords : 0)}, kSecondLeft - line_x - 10};
    return {.main = {kDigitsRight - frequency_width(DigitFont::Main), foot - kMainHeight},
            .second = {kSecondLeft, second_y},
            .mark_x = kMarkX,
            .mark_size = kMarkSize,
            .mark_y = foot - kMainHeight / 2,
            .second_letter = {kMarkCenter, second_center},
            .frame = kFrameSize,
            .name = {{kDigitsRight, second_center}, kNameWidth, Align::Right},
            .message = line,
            .transmit_message = line,
            .words_y = second_center,
            .words_right = kSecondLeft,
            .words_above = kWordsTouchHeight / 2,
            .touch = {kLeft, kTouchY, kWidth - 2 * kLeft, touch_height}};
}

// ---- One row

constexpr float kRowMarkSize = 36, kRowFrameSize = 38;
constexpr float kRowGap = 9;  // From digits to their square or frame
constexpr float kRowRight = kWidth - kMargin;
constexpr float kRowSecondLeft = kRowRight - kRowFrameSize - kRowGap - frequency_width(DigitFont::Second);
constexpr float kRowMarkX = kMargin + frequency_width(DigitFont::Second) + kRowGap;
constexpr float kRowWordsY = 246;
constexpr float kRowWordsAbove = 18;  // Their touch areas reach down, to leave the frequency its own
constexpr float kRowTouchBelow = 24;

FieldLayout row_layout(KeyNamesShown names) {
    const bool words = names == KeyNamesShown::PressAndHold;
    const float top = kRowDigitsBottom - kSecondHeight;
    const float center = top + kSecondHeight / 2;
    const float touch_bottom = words ? kRowWordsY - kRowWordsAbove : kRowDigitsBottom + kRowTouchBelow;
    const FieldLine line = {{kRowRight, center}, kRowRight - kRowSecondLeft, Align::Right};
    return {.kind = Kind::Row,
            .main_font = DigitFont::Second,
            .main = {kMargin, top},
            .second = {kRowSecondLeft, top},
            .leftmost = kMargin,
            .mark_x = kRowMarkX,
            .mark_size = kRowMarkSize,
            .mark_gap = kRowGap,
            .mark_y = center,
            .letter = TextSize::k28,
            .channel = TextSize::k18,
            .second_letter = {kRowRight - kRowFrameSize / 2, center},
            .frame = kRowFrameSize,
            .name = line,
            .message = line,
            .transmit_message = line,
            .words_y = kRowWordsY,
            .words_right = kRowSecondLeft,
            .words_above = kRowWordsAbove,
            .touch = {kMargin, kTouchY, kRowMarkX + kRowMarkSize - kMargin, touch_bottom - kTouchY}};
}

// ---- In the top panel

constexpr float kTopMarkSize = 52 / 1.5f, kTopFrameSize = 32 / 1.5f;
constexpr float kTopGap = 4;      // From digits to their square or frame
constexpr float kBoundBefore = 16;  // Nine digits may begin this much left of eight
constexpr float kRightEdge = top_layout::kRightEdge;

// The sound below opens the filter choice too, but for what the touch areas of the bottom line take of it
constexpr Rect sound_touch(KeyNamesShown names) {
    Rect area = sound_area(names, Waterfall::Large).area;
    area.h = line_top(names) - kLineTouchBefore - area.y;
    return area;
}

// What every arrangement of the meters has in common. main_y: top of the large digits
FieldLayout top_layout_of(KeyNamesShown names, DigitFont font, float main_x, float main_y) {
    return {.kind = Kind::Top,
            .main_font = font,
            .second_font = DigitFont::Small,
            .main = {main_x, main_y},
            .mark_x = kRightEdge - kTopMarkSize,
            .mark_size = kTopMarkSize,
            .mark_gap = kTopGap,
            .mark_y = main_y + digit_height(font) / 2,
            .mark_right = kRightEdge,
            .letter = TextSize::k28,
            .channel = TextSize::k18,
            .frame = kTopFrameSize,
            .frame_line = 2,
            .second_letter_size = TextSize::k18,
            .name_size = TextSize::k28,
            .filter_touch = sound_touch(names)};
}

// In the place of the picture of the filter and the gains, the second frequency in the row above
FieldLayout beside_three_meters(KeyNamesShown names) {
    using namespace top_layout;
    constexpr float kBaseline = kWide ? 166 / 1.5f : 111;
    constexpr float kMainY = kBaseline - digit_height(DigitFont::Top);
    constexpr float kRowEnd = 8;  // Before the radio mark
    FieldLayout layout = top_layout_of(names, DigitFont::Top, kFilterX, kMainY);
    layout.leftmost = layout.second_leftmost = kFilterX - kBoundBefore;
    layout.second = {kFilterX, kFirstLineY - digit_height(DigitFont::Small) / 2};
    layout.second_letter = {kFilterX + frequency_width(DigitFont::Small) + kTopGap + kTopFrameSize / 2, kFirstLineY};
    const FieldLine line = {{kFilterX, kFirstLineY}, kRightX - kRowEnd - kFilterX};
    layout.name = layout.message = layout.transmit_message = line;
    layout.touch = {kFilterX - 8, kMainY - 4, kWidth - kFilterX + 8, kWordsTouchY - kMainY + 4};
    return layout;
}

// At the top of the right half, the second frequency at the end of the row at its foot
FieldLayout beside_one_meter(KeyNamesShown names) {
    using namespace top_layout;
    constexpr float kBaseline = kWide ? 88 / 1.5f : 59;
    constexpr float kMainY = kBaseline - digit_height(DigitFont::Second);
    constexpr float kFromLine = 4;  // Nine digits stay clear of the line between the halves
    // A message on transmit ends before the short SWR
    constexpr float kMessageWidth = kRightEdge - half::kRightX - (kMeterNameWidth + half::kShortPitch * (kSegments / 2)) - 8;
    FieldLayout layout = top_layout_of(names, DigitFont::Second, half::kRightX, kMainY);
    layout.leftmost = half::kMiddleX + kFromLine;
    layout.second = {kRightEdge - kTopFrameSize - kTopGap - frequency_width(DigitFont::Small),
                     half::kRowY - digit_height(DigitFont::Small) / 2};
    layout.second_letter = {kRightEdge - kTopFrameSize / 2, half::kRowY};
    layout.second_on_transmit = false;
    layout.name = {{kRightEdge, half::kRowY}, kRightEdge - half::kRowPartX, Align::Right};
    layout.message = {{kRightEdge, half::kRowY}, kMessageWidth, Align::Right};
    layout.transmit_message = {{half::kRightX, half::kRowY}, kMessageWidth};
    layout.touch = {half::kRightX - 8, 0, kWidth - half::kRightX + 8, kMainY + digit_height(DigitFont::Second) + 5};
    return layout;
}

}  // namespace

FieldLayout field_layout(KeyNamesShown names, Waterfall waterfall, MetersAtTop meters, float bottom) {
    switch (waterfall) {
        case Waterfall::Small: return row_layout(names);
        case Waterfall::Large: return meters == MetersAtTop::OneLarge ? beside_one_meter(names) : beside_three_meters(names);
        case Waterfall::Off: break;
    }
    return tall_layout(names, bottom);
}

}  // namespace ui

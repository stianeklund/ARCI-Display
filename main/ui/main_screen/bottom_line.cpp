#include "main_screen/bottom_line.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr float kEnd = kWidth - kMargin;

// Where each begins
struct Columns {
    float data, band, agc, antenna;
};

// Widths in the mockup of the small screen, which has 768 between its margins
constexpr float kStretch = (kWidth - 2 * kMargin) / 768;
constexpr Columns kAlone = {.data = kMargin + 120 * kStretch,
                            .band = kMargin + 206 * kStretch,
                            .agc = kMargin + 320 * kStretch,
                            .antenna = kMargin + 490 * kStretch};
// As close as the longest words allow, to leave room for SPLIT, RIT and XIT
constexpr Columns kBesideShifts = {.data = 120, .band = 186, .agc = 288, .antenna = kWide ? 450 : 430};
// From the right: the longest offset, then XIT, RIT and SPLIT
constexpr float kXitX = kEnd - 105;
constexpr float kRitX = kXitX - 52;
constexpr float kSplitX = kRitX - 72;
constexpr float kShiftTouch = 52;            // Width of RIT and XIT
constexpr float kShiftTouchBefore = 9;

constexpr TextStyle kAntennaStyle = {.size = TextSize::k18, .weight = Weight::Wide};
constexpr float kLongestAntenna = 170;
constexpr float kAfterAntenna = 16;  // Before SPLIT
constexpr TextStyle kOffsetStyle = {.size = TextSize::k24, .align = Align::Right, .weight = Weight::Wide};

}  // namespace

void BottomLine::create(lv_obj_t *parent, float top, bool shifts, Callback<BottomKey> on_press) {
    top_ = top;
    shifts_ = shifts;
    const Columns &at = shifts ? kBesideShifts : kAlone;
    const float touch_top = top - kLineTouchBefore;
    create_part(parent, {0, touch_top, kWidth, kLineHeight + kLineTouchBefore});
    const auto field = [&](LineField &one, const char *name, float x, float width, BottomKey key, bool gives_way = false) {
        one.create(obj(), name, {.x = x, .top = top, .width = width, .name_gives_way = gives_way}, key, on_press);
    };
    const auto lamp = [&](LampWord &one, const char *word, float x, float before, float width, BottomKey key) {
        one.create(obj(), word,
                   {.x = x, .y = top + kLineHeight / 2, .bar_y = top, .touch = {x - before, touch_top, width, kLineTouchHeight}},
                   key, Weight::Wide, on_press);
    };
    field(mode_, "", kMargin, at.data - kMargin, BottomKey::Mode);
    lamp(data_, "DATA", at.data, kLineTouchBefore, at.band - at.data, BottomKey::Data);
    field(band_, "", at.band, at.agc - at.band, BottomKey::Band);
    field(agc_, "AGC", at.agc, at.antenna - at.agc, BottomKey::Agc);
    antenna_x_ = at.antenna;
    longest_antenna_ = kLongestAntenna;
    if (!shifts) {
        field(antenna_key_, "ANT", at.antenna, kEnd - at.antenna, BottomKey::Antenna);
        return;
    }
    longest_antenna_ = kSplitX - kAfterAntenna - at.antenna;
    // Its touch area ends where that of SPLIT begins
    field(antenna_key_, "ANT", at.antenna, kSplitX - kShiftTouchBefore + kLineTouchBefore - at.antenna, BottomKey::Antenna,
          true);
    lamp(split_, "SPLIT", kSplitX, kShiftTouchBefore, kRitX - kSplitX, BottomKey::Split);
    lamp(rit_, "RIT", kRitX, kShiftTouchBefore, kShiftTouch, BottomKey::Rit);
    lamp(xit_, "XIT", kXitX, kShiftTouchBefore, kShiftTouch, BottomKey::Xit);
}

void BottomLine::show(const BottomValues &values) {
    const bool off = values.radio == RadioState::Off, antenna_key = values.antenna_touch == AntennaTouch::TouchKey;
    for (const Part *part : {static_cast<Part *>(&mode_), static_cast<Part *>(&data_), static_cast<Part *>(&band_), static_cast<Part *>(&agc_)}) {
        lv_obj_set_hidden(part->obj(), off);
    }
    lv_obj_set_hidden(antenna_key_.obj(), off || !antenna_key);
    const BottomLooks looks = looks_of(values);
    show_antenna(off || antenna_key ? "" : values.antenna, looks.antenna.name_color);
    if (shifts_) show_shifts(values, looks);
    if (off) return;
    mode_.show(values.mode, looks.opens);
    data_.show(looks.data);
    band_.show(values.band, looks.opens);
    agc_.show(values.agc, looks.agc);
    antenna_key_.show(values.antenna, looks.opens);
}

void BottomLine::show_shifts(const BottomValues &values, const BottomLooks &looks) {
    const bool off = values.radio == RadioState::Off;
    for (const Part *part : {static_cast<Part *>(&split_), static_cast<Part *>(&rit_), static_cast<Part *>(&xit_)}) {
        lv_obj_set_hidden(part->obj(), off);
    }
    const bool shifted = values.shifts.rit.value_or(false) || values.shifts.xit.value_or(false);
    const char *offset = off || !shifted ? "" : values.shifts.offset;
    const lv_color_t color = values.radio == RadioState::NoLink ? color::kOff : color::kValue;
    if (std::strcmp(offset, offset_) != 0 || !lv_color_eq(color, offset_color_)) {
        const float width = std::max(text_width(offset, kOffsetStyle.size, kOffsetStyle.weight),
                                     text_width(offset_, kOffsetStyle.size, kOffsetStyle.weight));
        std::strncpy(offset_, offset, sizeof offset_ - 1);
        offset_color_ = color;
        redraw({kEnd - width - 2, top_ + kLineHeight / 2 - 14, width + 4, 28});
    }
    if (off) return;
    split_.show(looks.split);
    rit_.show(looks.rit);
    xit_.show(looks.xit);
}

void BottomLine::show_antenna(const char *name, lv_color_t color) {
    char shown[sizeof antenna_] = "";
    if (name[0] != 0) {
        char text[sizeof antenna_];
        std::snprintf(text, sizeof text, "ANT: %s", name);
        // Beside the shifts the word goes before the name is cut
        const bool word = !shifts_ || text_width(text, kAntennaStyle.size, kAntennaStyle.weight) <= longest_antenna_;
        fit_text(word ? text : name, longest_antenna_, kAntennaStyle.size, shown, sizeof shown, kAntennaStyle.weight);
    }
    if (std::strcmp(shown, antenna_) == 0 && lv_color_eq(color, antenna_color_)) return;
    const float width = std::max(text_width(shown, kAntennaStyle.size, kAntennaStyle.weight),
                                 text_width(antenna_, kAntennaStyle.size, kAntennaStyle.weight));
    std::memcpy(antenna_, shown, sizeof antenna_);
    antenna_color_ = color;
    redraw({(shifts_ ? antenna_x_ : kEnd - width) - 2, top_ + kLineHeight / 2 - 13, width + 4, 25});
}

void BottomLine::draw(Painter &painter) const {
    painter.rect({0, top_, kWidth, kLineHeight}, color::kPanel);
    const float y = top_ + kLineHeight / 2;
    TextStyle style = kAntennaStyle;
    style.color = antenna_color_;
    style.align = shifts_ ? Align::Left : Align::Right;
    painter.text(antenna_, shifts_ ? antenna_x_ : kEnd, y, style);
    TextStyle offset = kOffsetStyle;
    offset.color = offset_color_;
    painter.text(offset_, kEnd, y, offset);
}

}  // namespace ui

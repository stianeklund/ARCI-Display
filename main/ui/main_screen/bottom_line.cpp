#include "main_screen/bottom_line.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

// Widths in the mockup of the small screen, which has 768 between its margins
constexpr float kStretch = (kWidth - 2 * kMargin) / 768;
constexpr float kDataX = kMargin + 120 * kStretch;
constexpr float kBandX = kDataX + 86 * kStretch;
constexpr float kAgcX = kBandX + 114 * kStretch;
constexpr float kAntennaX = kAgcX + 170 * kStretch;
constexpr float kEnd = kWidth - kMargin;

constexpr TextStyle kAntennaStyle = {.size = TextSize::k18, .align = Align::Right, .weight = Weight::Wide};
constexpr float kLongestAntenna = 170;

}  // namespace

void BottomLine::create(lv_obj_t *parent, Callback<BottomKey> on_press) {
    const float top = kBottomRowY - kLineTouchBefore;
    create_part(parent, {0, top, kWidth, kTwoLineNamesY - top});
    mode_.create(obj(), "", kMargin, kDataX - kMargin, BottomKey::Mode, on_press);
    data_.create(obj(), "DATA",
                 {.x = kDataX, .y = kBottomLineY, .bar_y = kBottomRowY,
                  .touch = {kDataX - kLineTouchBefore, top, kBandX - kDataX, kLineTouchHeight}},
                 BottomKey::Data, Weight::Wide, on_press);
    band_.create(obj(), "", kBandX, kAgcX - kBandX, BottomKey::Band, on_press);
    agc_.create(obj(), "AGC", kAgcX, kAntennaX - kAgcX, BottomKey::Agc, on_press);
    antenna_key_.create(obj(), "ANT", kAntennaX, kEnd - kAntennaX, BottomKey::Antenna, on_press);
}

void BottomLine::show(const BottomValues &values) {
    const bool off = values.radio == RadioState::Off, antenna_key = values.antenna_touch == AntennaTouch::TouchKey;
    for (const Part *part : {static_cast<Part *>(&mode_), static_cast<Part *>(&data_), static_cast<Part *>(&band_), static_cast<Part *>(&agc_)}) {
        lv_obj_set_hidden(part->obj(), off);
    }
    lv_obj_set_hidden(antenna_key_.obj(), off || !antenna_key);
    const BottomLooks looks = looks_of(values);
    show_antenna(off || antenna_key ? "" : values.antenna, looks.antenna.name_color);
    if (off) return;
    mode_.show(values.mode, looks.opens);
    data_.show(looks.data);
    band_.show(values.band, looks.opens);
    agc_.show(values.agc, looks.agc);
    antenna_key_.show(values.antenna, looks.opens);
}

void BottomLine::show_antenna(const char *name, lv_color_t color) {
    char shown[sizeof antenna_] = "";
    if (name[0] != 0) {
        char text[sizeof antenna_];
        std::snprintf(text, sizeof text, "ANT: %s", name);
        fit_text(text, kLongestAntenna, kAntennaStyle.size, shown, sizeof shown, kAntennaStyle.weight);
    }
    if (std::strcmp(shown, antenna_) == 0 && lv_color_eq(color, antenna_color_)) return;
    const float width = std::max(text_width(shown, kAntennaStyle.size, kAntennaStyle.weight),
                                 text_width(antenna_, kAntennaStyle.size, kAntennaStyle.weight));
    std::memcpy(antenna_, shown, sizeof antenna_);
    antenna_color_ = color;
    redraw({kEnd - width - 2, kBottomLineY - 13, width + 4, 25});
}

void BottomLine::draw(Painter &painter) const {
    painter.rect({0, kBottomRowY, kWidth, kTwoLineNamesY - kBottomRowY}, color::kPanel);
    TextStyle style = kAntennaStyle;
    style.color = antenna_color_;
    painter.text(antenna_, kEnd, kBottomLineY, style);
}

}  // namespace ui

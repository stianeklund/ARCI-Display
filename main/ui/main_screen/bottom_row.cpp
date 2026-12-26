#include "main_screen/bottom_row.h"

#include "main_screen/layout.h"

namespace ui {
namespace {
using namespace main_layout;

constexpr BottomField::Lines kAboveKeyNames = {.top = kBottomRowY, .name = 22, .value = 52, .end = kKeyNamesY};
constexpr BottomField::Lines kAlone = {.top = kLowBottomRowY, .name = 26, .value = 60, .end = kHeight};

// "160 m" and "SLOW" would nearly touch in the middle of their columns, and "FSK-R" would start before the margin
constexpr float kModeShift = 2, kBandShift = -4, kAgcShift = 4, kAntennaShift = 4;

const char *lamp_text(std::optional<bool> on, const char *on_text) { return !on ? "---" : *on ? on_text : "OFF"; }
}  // namespace

void BottomRow::create(lv_obj_t *parent, bool above_key_names, Callback<BottomKey> on_press) {
    const BottomField::Lines &lines = above_key_names ? kAboveKeyNames : kAlone;
    create_part(parent, {0, lines.top - kBottomTouchAbove, kWidth, lines.end - lines.top + kBottomTouchAbove});
    create_panel(obj(), {0, lines.top, kWidth, lines.end - lines.top}, color::kPanel);
    mode_.create_key(obj(), lines, "MODE", 0, BottomKey::Mode, on_press, kModeShift);
    data_.create_key(obj(), lines, "DATA", 1, BottomKey::Data, on_press);
    band_.create_key(obj(), lines, "BAND", 2, BottomKey::Band, on_press, kBandShift);
    agc_.create_key(obj(), lines, "AGC", 3, BottomKey::Agc, on_press, kAgcShift);
    antenna_.create_text(obj(), lines, "ANT", 4, kAntennaShift);
    antenna_key_.create_key(obj(), lines, "ANTENNA", 4, BottomKey::Antenna, on_press, kAntennaShift);
    split_.create_key(obj(), lines, "SPLIT", 6, BottomKey::Split, on_press);
    rit_.create_key(obj(), lines, "RIT", 7, BottomKey::Rit, on_press);
    xit_.create_key(obj(), lines, "XIT", 8, BottomKey::Xit, on_press);
}

void BottomRow::show(const BottomValues &values) {
    const bool off = values.radio == RadioState::Off, link = values.radio != RadioState::NoLink;
    const bool antenna_key = values.antenna_touch == AntennaTouch::TouchKey;
    for (BottomField *field : {&mode_, &data_, &band_, &agc_, &split_, &rit_, &xit_}) lv_obj_set_hidden(field->obj(), off);
    lv_obj_set_hidden(antenna_.obj(), off || antenna_key);
    lv_obj_set_hidden(antenna_key_.obj(), off || !antenna_key);
    if (off) return;
    if (link != link_) redraw();  // Every field changes: one area instead of eight
    link_ = link;

    const BottomLooks looks = looks_of(values);
    const ShiftValues &shifts = values.shifts;
    mode_.show(values.mode, looks.opens);
    band_.show(values.band, looks.opens);
    antenna_key_.show(values.antenna, looks.opens);
    antenna_.show(values.antenna, looks.antenna);
    agc_.show(values.agc, looks.agc);
    data_.show(lamp_text(values.data, "ON"), looks.data);
    split_.show(lamp_text(shifts.split, shifts.split_offset), looks.split);
    rit_.show(lamp_text(shifts.rit, shifts.offset), looks.rit);
    xit_.show(lamp_text(shifts.xit, shifts.offset), looks.xit);
}

}  // namespace ui

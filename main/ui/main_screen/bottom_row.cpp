#include "main_screen/bottom_row.h"

#include "main_screen/layout.h"

namespace ui {

using namespace main_layout;

void BottomRow::create(lv_obj_t *screen, Callback<BottomKey> on_press) {
    // The touch areas start a little above the panel
    create_part(screen, {0, kBottomTouchY, kWidth, kKeyNamesY - kBottomTouchY});
    create_panel(obj(), {0, kBottomRowY, kWidth, kKeyNamesY - kBottomRowY}, color::kPanel);
    mode_.create_key(obj(), "MODE", 0, BottomKey::Mode, on_press);
    data_.create_key(obj(), "DATA", 1, BottomKey::Data, on_press);
    band_.create_key(obj(), "BAND", 2, BottomKey::Band, on_press);
    agc_.create_key(obj(), "AGC", 3, BottomKey::Agc, on_press);
    antenna_.create_text(obj(), "ANT", 4);
    antenna_key_.create_key(obj(), "ANTENNA", 4, BottomKey::Antenna, on_press);
    split_.create_key(obj(), "SPLIT", 6, BottomKey::Split, on_press);
    rit_.create_key(obj(), "RIT", 7, BottomKey::Rit, on_press);
    xit_.create_key(obj(), "XIT", 8, BottomKey::Xit, on_press);
}

void BottomRow::show(const BottomRowValues &values) {
    const bool off = values.radio == RadioState::Off, link = values.radio != RadioState::NoLink;
    const bool transmit = values.radio == RadioState::Transmit;
    const bool antenna_key = values.antenna_touch == AntennaTouch::TouchKey;
    for (BottomField *field : {&mode_, &data_, &band_, &agc_, &split_, &rit_, &xit_}) lv_obj_set_hidden(field->obj(), off);
    lv_obj_set_hidden(antenna_.obj(), off || antenna_key);
    lv_obj_set_hidden(antenna_key_.obj(), off || !antenna_key);
    if (off) return;
    if (link != link_) redraw();  // Every field changes: one area instead of eight
    link_ = link;

    const lv_color_t value_color = link ? color::kValue : color::kOff;

    BottomField::Look opens = {.name_color = link ? color::kOn : color::kOff,
                               .value_color = value_color,
                               .triangle = link && !transmit,
                               .touch = link};
    mode_.show(values.mode, opens);
    band_.show(values.band, opens);
    antenna_key_.show(values.antenna, opens);
    antenna_.show(values.antenna, {.name_color = link ? color::kIdle : color::kOff, .value_color = value_color});
    opens.triangle = link;
    if (transmit) opens.value_color = color::kIdle;
    if (!values.agc_available) {
        opens.name_color = opens.value_color = color::kOff;
        opens.triangle = false;
    }
    agc_.show(values.agc, opens);

    const auto show_lamp = [&](BottomField &field, std::optional<bool> on, const char *on_text, bool available = true) {
        const bool lit = on.value_or(false) && link;
        const auto bar = !available ? BottomField::Bar::None : lit ? BottomField::Bar::Lit : BottomField::Bar::Unlit;
        field.show(!on ? "---" : *on ? on_text : "OFF", {.name_color = lit ? color::kOn : color::kOff,
                                          .value_color = lit ? color::kValue : color::kOff,
                                          .bar = bar,
                                          .touch = link && available});
    };
    show_lamp(data_, values.data, "ON", values.data_available);
    show_lamp(split_, values.split, values.split_offset);
    show_lamp(rit_, values.rit, values.offset);
    show_lamp(xit_, values.xit, values.offset);
}

}  // namespace ui

#include "main_screen/bottom_values.h"

namespace ui {
namespace {

BottomLook lamp(std::optional<bool> on, bool link, bool available = true) {
    using Bar = BottomLook::Bar;
    const bool lit = on.value_or(false) && link;
    return {.name_color = lit ? color::kOn : color::kOff,
            .value_color = lit ? color::kValue : color::kOff,
            .bar = !available ? Bar::None : lit ? Bar::Lit : Bar::Unlit,
            .touch = link && available};
}

}  // namespace

BottomLooks looks_of(const BottomValues &values) {
    const bool link = values.radio != RadioState::NoLink, transmit = values.radio == RadioState::Transmit;
    const lv_color_t value_color = link ? color::kValue : color::kOff;
    BottomLooks looks = {
        .opens = {.name_color = link ? color::kOn : color::kOff,
                  .value_color = value_color,
                  .triangle = link && !transmit,
                  .touch = link},
        .agc = {},
        .antenna = {.name_color = link ? color::kIdle : color::kOff, .value_color = value_color},
        .data = lamp(values.data, link, values.data_available),
        .split = lamp(values.shifts.split, link),
        .rit = lamp(values.shifts.rit, link),
        .xit = lamp(values.shifts.xit, link),
    };
    if (values.shifts.touch == FunctionTouch::ShowOnly) looks.split.touch = looks.rit.touch = looks.xit.touch = false;
    looks.agc = looks.opens;
    looks.agc.triangle = link;
    if (transmit) looks.agc.value_color = color::kIdle;
    if (!values.agc_available) {
        looks.agc.name_color = looks.agc.value_color = color::kOff;
        looks.agc.triangle = false;
    }
    return looks;
}

}  // namespace ui

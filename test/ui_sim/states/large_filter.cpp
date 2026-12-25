#include <cstring>

#include "states.h"

namespace {

using Data = ui::LargeFilterData;
using Form = Data::Form;
using Handles = Data::Handles;
using ui::FilterHandle;

constexpr Data kSsb = {.form = Form::Filter, .low_hz = 200, .high_hz = 2800, .width_hz = 2600, .center_hz = 1500, .filter = 0, .notch = 0};
constexpr Data kCw = {.form = Form::Filter, .handles = Handles::WidthAndShift, .ruler = {0, 1450, 100, 200}, .low_hz = 450,
                      .high_hz = 950, .width_hz = 500, .center_hz = 700, .pitch_hz = 700, .filter = 0, .notch = 0, .auto_notch = false};

struct Notch {
    int hz;
    int option;
};
constexpr Data with(Data data, Form form, FilterHandle active, Notch notch = {0, 0}) {
    data.form = form;
    data.active = active;
    data.notch_hz = notch.hz;
    data.notch = notch.option;
    data.notch_wide = notch.option == 3;
    return data;
}

constexpr struct {
    const char *name;
    Data data;
} kStates[] = {
    {"Filter_by_touch", kSsb},
    {"Filter_by_touch_in_CW", kCw},
    {"Filter_by_touch_with_notch", with(kSsb, Form::Filter, FilterHandle::None, {1150, 2})},
    {"Choose_notch", with(kSsb, Form::Notch, FilterHandle::None)},
    {"Set_notch_by_touch", with(kSsb, Form::Notch, FilterHandle::Notch, {1150, 2})},
    {"Set_wide_notch_near_an_edge", with(kSsb, Form::Notch, FilterHandle::Notch, {2680, 3})},
    {"Set_notch_in_CW", with(kCw, Form::Notch, FilterHandle::Notch, {810, 2})},
    {"Turn_low_cut", with(kSsb, Form::Knob, FilterHandle::LowCut)},
    {"Turn_high_cut_on_transmit", with(kSsb, Form::Knob, FilterHandle::HighCut)},
    {"Turn_CW_width", with(kCw, Form::Knob, FilterHandle::Width)},
    {"Turn_notch", with(kSsb, Form::Knob, FilterHandle::Notch, {1150, 2})},
};

}  // namespace

ui::LargeFilterData large_filter_state(const char *state) {
    for (const auto &one : kStates) {
        if (std::strcmp(one.name, state) == 0) return one.data;
    }
    return {};
}

#include "large_filter_data.h"

using radio::FilterControl;
using radio::FilterKind;
using ui::FilterHandle;
using ui::LargeFilterData;

namespace {

constexpr int kWideNotch = 3;  // radio::FilterReadings::notch

FilterHandle handle_of(FilterControl control) {
    switch (control) {
        case FilterControl::LowCut: return FilterHandle::LowCut;
        case FilterControl::HighCut: return FilterHandle::HighCut;
        case FilterControl::Width: return FilterHandle::Width;
        case FilterControl::Shift: return FilterHandle::Shift;
        case FilterControl::Notch: break;
    }
    return FilterHandle::Notch;
}

LargeFilterData::Handles handles_of(FilterKind kind) {
    if (has_control(kind, FilterControl::Shift)) return LargeFilterData::Handles::WidthAndShift;
    return has_control(kind, FilterControl::Width) ? LargeFilterData::Handles::Width : LargeFilterData::Handles::Cuts;
}

}  // namespace

LargeFilterData large_filter_data(const radio::FilterEditor &editor, LargeFilterData::Form form,
                                  std::optional<FilterControl> active, bool solid, const std::optional<HeardFilter> &heard) {
    const radio::FilterReadings &readings = editor.shown();
    const radio::FilterView radio_view = filter_view(readings);
    const radio::FilterView view = heard ? heard->view : radio_view;
    const int notch_hz = manual_notch_hz(readings);
    if (form == LargeFilterData::Form::Notch && notch_hz > 0) active = FilterControl::Notch;
    const bool notch_active = active == FilterControl::Notch;
    radio::FilterRuler ruler = notch_active ? editor.ruler_with_notch() : editor.ruler();
    if (heard) ruler = notch_active ? radio::notch_ruler(view, notch_hz) : heard->ruler;
    LargeFilterData::Handles handles = handles_of(view.kind);
    // The listening filter has a center of its own in every mode without cuts, also where the radio has none
    if (heard && handles == LargeFilterData::Handles::Width) handles = LargeFilterData::Handles::WidthAndShift;
    return {.form = form,
            .handles = handles,
            .ruler = {ruler.from_hz, ruler.to_hz, ruler.minor_hz, ruler.major_hz},
            .low_hz = view.low_hz,
            .high_hz = view.high_hz,
            .width_hz = view.width_hz,
            .center_hz = view.center_hz,
            .pitch_hz = view.kind == FilterKind::Cw ? view.pitch_hz : 0,
            .notch_hz = notch_active || ruler.holds(notch_hz) ? notch_hz : 0,
            .notch_wide = readings.notch == kWideNotch,
            .active = active ? handle_of(*active) : FilterHandle::None,
            .filter = readings.filter > 0 ? readings.filter - 1 : -1,
            .notch = readings.notch,
            .auto_notch = view.kind != FilterKind::Cw,
            .solid = solid,
            .listening = heard.has_value(),
            .radio_low_hz = heard ? radio_view.low_hz : 0,
            .radio_high_hz = heard ? radio_view.high_hz : -1};
}

FilterControl control_of(FilterHandle handle) {
    switch (handle) {
        case FilterHandle::LowCut: return FilterControl::LowCut;
        case FilterHandle::HighCut: return FilterControl::HighCut;
        case FilterHandle::Width: return FilterControl::Width;
        case FilterHandle::Shift: return FilterControl::Shift;
        case FilterHandle::Notch:
        case FilterHandle::None: break;
    }
    return FilterControl::Notch;
}

#include "turned_filter.h"

namespace radio {
namespace {

FilterReadings without_values(FilterReadings r) {
    r.sh = r.sl = r.fw_hz = r.shift_hz = r.notch_position = -1;
    return r;
}

// Only one value at a time: no hand turns two knobs in the same moment
std::optional<FilterControl> changed_control(const FilterReadings &before, const FilterReadings &now) {
    constexpr FilterControl kControls[] = {FilterControl::LowCut, FilterControl::HighCut, FilterControl::Width,
                                           FilterControl::Shift, FilterControl::Notch};
    const FilterKind kind = filter_kind(now);
    std::optional<FilterControl> result;
    for (const FilterControl control : kControls) {
        if (!has_control(kind, control)) continue;
        if (control == FilterControl::Notch && manual_notch_hz(now) == 0) continue;
        const FilterCommand command = command_of(kind, control);
        const int old_value = value_of(before, command), value = value_of(now, command);
        if (value == old_value) continue;
        if (result || old_value < 0) return {};
        result = control;
    }
    return result;
}

}  // namespace

void TurnedFilter::set_radio(const FilterReadings &readings, const Place &place, bool by_knob, uint32_t now_ms) {
    tick(now_ms);
    const FilterReadings before = readings_;
    const bool other = !(place == place_) || !(without_values(readings) == without_values(before));
    readings_ = readings;
    place_ = place;
    if (other) {
        settled_ = false;
        settling_since_ms_ = now_ms;
        forget();
    }
    if (!settled_ || !by_knob) return;
    if (const auto control = changed_control(before, readings)) show(*control, now_ms, kTurnedMs);
}

void TurnedFilter::tick(uint32_t now_ms) {
    if (now_ms - settling_since_ms_ >= kSettleMs) settled_ = true;
    if (control_ && now_ms - since_ms_ >= shown_ms_) forget();
}

void TurnedFilter::show(FilterControl control, uint32_t now_ms, uint32_t shown_ms) {
    control_ = control;
    since_ms_ = now_ms;
    shown_ms_ = shown_ms;
}

}  // namespace radio

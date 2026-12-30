#include "filter_scale.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <span>

#include "notch.h"

namespace radio {
namespace {

using Steps = std::span<const uint16_t>;

constexpr uint16_t kLowCut[] = {0, 50, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000};
constexpr uint16_t kHighCut[] = {1000, 1200, 1400, 1600, 1800, 2000, 2200, 2400, 2600, 2800, 3000, 3400, 4000, 5000};
constexpr uint16_t kAmLowCut[] = {0, 100, 200, 300};
constexpr uint16_t kAmHighCut[] = {2500, 3000, 4000, 5000};
constexpr uint16_t kSsbWidth[] = {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000, 1500, 2000, 2500};
constexpr uint16_t kSsbShift[] = {1000, 1100, 1200, 1300, 1400, 1500, 1600, 1700, 1750, 1800, 1900, 2000, 2100, 2210};
constexpr uint16_t kCwWidth[] = {50, 80, 100, 150, 200, 250, 300, 400, 500, 600, 1000, 1500, 2000, 2500};
constexpr uint16_t kFskWidth[] = {250, 500, 1000, 1500};

// ARCI cuts anything between two of these to the lower one
constexpr uint16_t kCwShift[] = {300, 350, 400, 450, 500, 550, 600, 650, 700, 750, 800, 850, 900, 950, 1000};

constexpr int kBetweenCuts = 200;     // The least the design leaves between the two cuts
constexpr int kUsualPitch = 700;      // Until the radio has told it
constexpr int kFskAbovePitch = 1500;  // FSK is drawn at its own, higher tones
constexpr int kLeastWidth = 50;       // Lower: not known, or the narrow flag of FM

Steps low_steps(FilterKind kind) { return kind == FilterKind::AmCuts ? Steps(kAmLowCut) : Steps(kLowCut); }
Steps high_steps(FilterKind kind) { return kind == FilterKind::AmCuts ? Steps(kAmHighCut) : Steps(kHighCut); }

// The radio takes a number above the end of its table as the last one
int step_at(Steps steps, int index) { return steps[std::min<size_t>(index, steps.size() - 1)]; }

// Not for the notch
Steps steps_of(FilterKind kind, FilterControl control) {
    switch (control) {
        case FilterControl::LowCut: return low_steps(kind);
        case FilterControl::HighCut: return high_steps(kind);
        case FilterControl::Shift: return kind == FilterKind::WidthShift ? Steps(kSsbShift) : Steps(kCwShift);
        default: return kind == FilterKind::WidthShift ? Steps(kSsbWidth) : kind == FilterKind::Cw ? Steps(kCwWidth) : Steps(kFskWidth);
    }
}

bool has_cuts(FilterKind kind) {
    return kind == FilterKind::Cuts || kind == FilterKind::AmCuts || kind == FilterKind::FmCuts;
}

void set_around(FilterView &view, int center_hz, int width_hz) {
    view.center_hz = center_hz;
    view.width_hz = width_hz;
    view.low_hz = center_hz - width_hz / 2;
    view.high_hz = center_hz + width_hz / 2;
}

}  // namespace

bool lower_sideband(int cat_mode) { return cat_mode == 1 || cat_mode == 6 || cat_mode == 7 || cat_mode == 11; }

FilterKind filter_kind(const FilterReadings &r) {
    switch (r.cat_mode) {
        case 1:
        case 2: return (r.data ? r.data_width_shift : r.width_shift) ? FilterKind::WidthShift : FilterKind::Cuts;
        case 11:
        case 12: return r.data_width_shift ? FilterKind::WidthShift : FilterKind::Cuts;
        case 3:
        case 7: return FilterKind::Cw;
        case 4: return FilterKind::FmCuts;
        case 5: return FilterKind::AmCuts;
        case 6:
        case 9: return FilterKind::Fsk;
        default: return FilterKind::Unknown;
    }
}

FilterView filter_view(const FilterReadings &r) {
    FilterView view = {.kind = filter_kind(r)};
    if (view.kind == FilterKind::Cw || view.kind == FilterKind::Fsk) {
        const bool fsk = view.kind == FilterKind::Fsk;
        view.pitch_hz = (r.pitch_hz > 0 ? r.pitch_hz : kUsualPitch) + (fsk ? kFskAbovePitch : 0);
        if (r.fw_hz >= kLeastWidth) set_around(view, !fsk && r.shift_hz > 0 ? r.shift_hz : view.pitch_hz, r.fw_hz);
        return view;
    }
    if (view.kind == FilterKind::Unknown || r.sh < 0 || r.sl < 0) return view;
    if (view.kind == FilterKind::WidthShift) {
        set_around(view, step_at(kSsbShift, r.sh), step_at(kSsbWidth, r.sl));
        view.low_hz = std::max(0, view.low_hz);
        return view;
    }
    view.low_hz = step_at(low_steps(view.kind), r.sl);
    view.high_hz = step_at(high_steps(view.kind), r.sh);
    view.width_hz = view.high_hz - view.low_hz;
    view.center_hz = view.low_hz + view.width_hz / 2;
    return view;
}

bool has_control(FilterKind kind, FilterControl control) {
    switch (control) {
        case FilterControl::LowCut:
        case FilterControl::HighCut: return has_cuts(kind);
        case FilterControl::Width: return kind == FilterKind::WidthShift || kind == FilterKind::Cw || kind == FilterKind::Fsk;
        case FilterControl::Shift: return kind == FilterKind::WidthShift || kind == FilterKind::Cw;
        case FilterControl::Notch: return kind != FilterKind::Unknown && has_notch(kind);
    }
    return false;
}

FilterCommand command_of(FilterKind kind, FilterControl control) {
    switch (control) {
        case FilterControl::LowCut: return FilterCommand::SL;
        case FilterControl::HighCut: return FilterCommand::SH;
        case FilterControl::Width: return kind == FilterKind::WidthShift ? FilterCommand::SL : FilterCommand::FW;
        case FilterControl::Shift: return kind == FilterKind::WidthShift ? FilterCommand::SH : FilterCommand::IS;
        case FilterControl::Notch: break;
    }
    return FilterCommand::BP;
}

int value_of(const FilterReadings &r, FilterCommand command) {
    switch (command) {
        case FilterCommand::SH: return r.sh;
        case FilterCommand::SL: return r.sl;
        case FilterCommand::FW: return r.fw_hz;
        case FilterCommand::IS: return r.shift_hz;
        case FilterCommand::BP: break;
    }
    return r.notch_position;
}

void set_value(FilterReadings &r, FilterCommand command, int value) {
    switch (command) {
        case FilterCommand::SH: r.sh = value; return;
        case FilterCommand::SL: r.sl = value; return;
        case FilterCommand::FW: r.fw_hz = value; return;
        case FilterCommand::IS: r.shift_hz = value; return;
        case FilterCommand::BP: r.notch_position = value; return;
    }
}

int next_value(const FilterReadings &r, FilterControl control, int way) {
    const FilterView view = filter_view(r);
    if (!has_control(view.kind, control)) return -1;
    if (control == FilterControl::Notch) {
        const int next = r.notch_position + way;
        return manual_notch_hz(r) == 0 || next > kNotchPositions ? -1 : next;
    }
    if (!view.known()) return -1;

    const int from = hz_of(r, control);
    const int lowest = control == FilterControl::HighCut ? view.low_hz + kBetweenCuts : 0;
    const int highest = control == FilterControl::LowCut ? view.high_hz - kBetweenCuts : INT_MAX;
    const Steps steps = steps_of(view.kind, control);
    int next = -1;
    for (size_t i = 0; i < steps.size(); i++) {
        if (steps[i] < lowest || steps[i] > highest || (steps[i] - from) * way <= 0) continue;
        next = static_cast<int>(i);
        if (way > 0) break;
    }
    // SH and SL have the number of the step
    const FilterCommand command = command_of(view.kind, control);
    return next < 0 || command == FilterCommand::SH || command == FilterCommand::SL ? next : steps[next];
}

int nearest_value(FilterKind kind, FilterControl control, int hz) {
    const Steps steps = steps_of(kind, control);
    size_t best = 0;
    for (size_t i = 1; i < steps.size(); i++) {
        if (std::abs(steps[i] - hz) < std::abs(steps[best] - hz)) best = i;
    }
    const FilterCommand command = command_of(kind, control);
    return command == FilterCommand::SH || command == FilterCommand::SL ? static_cast<int>(best) : steps[best];
}

int hz_of(const FilterReadings &r, FilterControl control) {
    const FilterView view = filter_view(r);
    switch (control) {
        case FilterControl::LowCut: return view.low_hz;
        case FilterControl::HighCut: return view.high_hz;
        case FilterControl::Width: return view.width_hz;
        case FilterControl::Shift: return view.center_hz;
        case FilterControl::Notch: break;
    }
    return manual_notch_hz(r);
}

int manual_notch_hz(const FilterReadings &r) {
    const bool manual = has_control(filter_kind(r), FilterControl::Notch) && is_manual_notch(r.notch) && r.notch_position >= 0;
    return manual ? notch_hz(r.notch_position) : 0;
}

FilterRuler filter_ruler(const FilterView &view) {
    if (view.kind == FilterKind::Cw || view.kind == FilterKind::Fsk) {
        // In steps, so that most changes of the filter leave the ruler where it is
        constexpr int kLeast = 750, kStep = 250, kRoom = 250;
        const int reach = std::max(view.high_hz - view.pitch_hz, view.pitch_hz - view.low_hz) + kRoom;
        const int side = view.known() ? std::max(kLeast, (reach + kStep - 1) / kStep * kStep) : kLeast;
        const int from = std::max(0, view.pitch_hz - side), to = view.pitch_hz + side;
        return {from, to, 100, to - from > 2000 ? 500 : 200};
    }
    if (view.kind == FilterKind::AmCuts || view.kind == FilterKind::FmCuts || view.high_hz > 4000) return {0, 5200, 200, 1000};
    if (view.high_hz > 3400) return {0, 4200, 200, 1000};
    return {};
}

FilterRuler notch_ruler(const FilterView &view, int notch_hz) {
    const FilterRuler ruler = filter_ruler(view);
    // The usual one holds every place of the notch, and every CW and FSK filter
    return notch_hz == 0 || ruler.holds(notch_hz) ? ruler : FilterRuler{};
}

}  // namespace radio

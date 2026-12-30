// The receive filter as the radio lets it be set: what can be changed in each mode, the steps it knows, and the ruler
// under its picture. One of these values is always a value the radio can report, so what is sent and what is shown agree.
#pragma once

#include <cstdint>

namespace radio {

enum class FilterKind : uint8_t {
    Unknown,  // The mode is not known yet
    Cuts,     // SSB and SSB-DATA with high and low cut
    AmCuts,
    FmCuts,
    WidthShift,  // SSB and SSB-DATA with width and shift, see menus 28 and 29
    Cw,
    Fsk,  // Only the width
};

enum class FilterControl : uint8_t { LowCut, HighCut, Width, Shift, Notch };
inline constexpr int kFilterControls = 5;

// The answers of the radio that hold the filter. What SH and SL mean depends on the mode and the menus
enum class FilterCommand : uint8_t { SH, SL, FW, IS, BP };

// As the radio told them. -1 is not known yet
struct FilterReadings {
    int cat_mode = 0;               // P1 of MD, or 11 and 12 for the DATA modes in IF
    bool data = false;              // DA
    bool width_shift = false;       // Menu 28: SSB
    bool data_width_shift = false;  // Menu 29: SSB-DATA
    int filter = -1;                // 1 is A, 2 is B
    int sh = -1, sl = -1;
    int fw_hz = -1;
    int pitch_hz = -1;     // Menu 40
    int shift_hz = -1;     // IS: the center of the CW filter
    int notch = -1;        // 0 off, 1 auto, 2 manual, 3 manual and wide
    int notch_position = -1;

    bool operator==(const FilterReadings &) const = default;
};

struct FilterView {
    FilterKind kind = FilterKind::Unknown;
    int low_hz = 0, high_hz = -1;  // High below low: not known yet. The low edge may be below 0
    int width_hz = 0, center_hz = 0;
    int pitch_hz = 0;              // Only in CW and FSK

    bool known() const { return high_hz >= low_hz; }
    bool operator==(const FilterView &) const = default;
};

// The modes in which a higher audio tone is a lower radio frequency, so that the pictures have 0 Hz at the right, as
// an SDR: LSB and its DATA, CW-R, and FSK, which is on the lower sideband where FSK-R is on the upper one
bool lower_sideband(int cat_mode);
FilterKind filter_kind(const FilterReadings &readings);
FilterView filter_view(const FilterReadings &readings);

// The small picture always starts at 0. It ends here
constexpr int small_picture_end_hz(FilterKind kind) {
    if (kind == FilterKind::AmCuts || kind == FilterKind::FmCuts) return 5000;
    return kind == FilterKind::Cw ? 1800 : 3600;
}

// AM and FM have no manual notch
constexpr bool has_notch(FilterKind kind) { return kind != FilterKind::AmCuts && kind != FilterKind::FmCuts; }

// Kenwood does not say what a position is in Hz. The limits are an estimate, until they are measured at the radio
inline constexpr int kNotchPositions = 127;
constexpr int notch_hz(int position) {
    constexpr int kLowestHz = 300, kHighestHz = 3000, kTens = kNotchPositions * 10;
    return kLowestHz + (position * (kHighestHz - kLowestHz) + kTens / 2) / kTens * 10;
}

// Only for a control that the kind has, see has_control()
bool has_control(FilterKind kind, FilterControl control);
FilterCommand command_of(FilterKind kind, FilterControl control);
int value_of(const FilterReadings &readings, FilterCommand command);
void set_value(FilterReadings &readings, FilterCommand command, int value);

// The value of the command one step higher or lower: way is 1 or -1. The two cuts stay apart. -1: there is none, or the
// control does not exist now, or the filter is not known
int next_value(const FilterReadings &readings, FilterControl control, int way);

// The value of the command whose step is nearest to hz, of two equally near the lower one. Not for the notch
int nearest_value(FilterKind kind, FilterControl control, int hz);

// The place of the cut, the width, the center or the notch
int hz_of(const FilterReadings &readings, FilterControl control);

// Where the manual notch is, 0: there is none
int manual_notch_hz(const FilterReadings &readings);

struct FilterRuler {
    int from_hz = 0, to_hz = 3600;
    int minor_hz = 100, major_hz = 500;  // Between two lines, and between two figures

    bool holds(const FilterView &view) const { return view.high_hz <= to_hz && (view.low_hz >= from_hz || from_hz == 0); }
    bool holds(int hz) const { return hz >= from_hz && hz <= to_hz; }
    bool operator==(const FilterRuler &) const = default;
};
FilterRuler filter_ruler(const FilterView &view);

// The same, but wide enough for the notch too. A notch left over from SSB can be far from a CW or FSK filter
FilterRuler notch_ruler(const FilterView &view, int notch_hz);

}  // namespace radio

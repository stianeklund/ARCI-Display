// The sections of the settings that are not in the firmware yet. Written like main/ui/settings/section_display:
// each table with its function can move to settings/section_*.cpp as it is.
#pragma once

#include <array>

#include "settings/setting_row.h"

namespace ui {

// What the radio and ARCI allow now
struct RadioAccess {
    bool locked = false, link = true, power = true, transmitting = false;
};
Reason why_locked(const RadioAccess &radio);     // Stored in ARCI or the radio
Reason why_no_change(const RadioAccess &radio);  // As above, and not while transmitting

struct MainScreenValues {
    int filter = 1, antenna = 0, meters = 1, key_names = 1, large_filter = 2, functions = 1;  // Options
};
std::span<const RowSpec> main_screen_specs();
std::array<RowValue, 6> main_screen_rows(const MainScreenValues &values);

struct MeterValues {
    bool smoothing = true, peak_hold = false, pep = true;
    int peak_fall_ms = 100;  // For one of 30 steps
};
std::span<const RowSpec> meter_specs();
std::array<RowValue, 4> meter_rows(const MeterValues &values);

struct CwValues {
    int sidetone = 5, pitch = 700;
    bool filter_follows = true;
    RadioAccess radio;
};
std::span<const RowSpec> cw_specs();
std::array<RowValue, 3> cw_rows(const CwValues &values);

struct AudioValues {
    std::array<int, 5> levels = {5, 5, 5, 5, 2};  // USB in and out, ACC2 in and out, FM mic gain
    RadioAccess radio;
};
std::span<const RowSpec> audio_specs();
std::array<RowValue, 5> audio_rows(const AudioValues &values);

struct CatValues {
    int auto_information = 1;  // Option
    bool polling = false, arci_updates = true;
    int transverter = 0;  // Option
    RadioAccess radio;
};
std::span<const RowSpec> cat_specs();
std::array<RowValue, 5> cat_rows(const CatValues &values);

struct AntennaSwitchValues {
    bool enabled = true, connected = true;
    RadioAccess radio;
};
const RowSpec &antenna_switch_spec();
RowValue antenna_switch_row(const AntennaSwitchValues &values);

}  // namespace ui

// Settings > CW
#pragma once

#include <array>

#include "settings/radio_access.h"

namespace ui {

// Left column: FilterFollows. Right column: the sidetone
enum class CwRow : uint8_t { FilterFollows, Sidetone, Pitch };

struct CwValues {
    int sidetone = kNotKnown;  // 0 to 20, 0 is off
    int pitch_hz = kNotKnown;  // 300 to 1000 in steps of 50
    bool filter_follows = false;
    int speed_wpm = kNotKnown;  // 4 to 60. Only the page of a build with the client shows it
    RadioAccess radio = {};
};

PageSpec cw_page();
std::array<RowValue, 3> cw_rows(const CwValues &values);

}  // namespace ui

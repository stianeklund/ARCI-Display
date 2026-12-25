// The entries of the radio's own menu (EX) that the settings screen changes. Values are as that menu shows them,
// the radio itself counts positions from 0.
#pragma once

#include <algorithm>

namespace radio {

struct RadioMenu {
    int number;
    int first;
    int last;
    int step = 1;

    constexpr int last_position() const { return (last - first) / step; }
    constexpr int value_at(int position) const { return first + position * step; }
    constexpr int position_of(int value) const { return (std::clamp(value, first, last) - first) / step; }
};

inline constexpr RadioMenu kSidetoneMenu{6, 0, 20};  // 0 is off
inline constexpr RadioMenu kCwPitchMenu{40, 300, 1000, 50};
inline constexpr RadioMenu kFmMicGainMenu{53, 1, 3};
inline constexpr RadioMenu kUsbInputMenu{71, 0, 9};
inline constexpr RadioMenu kUsbOutputMenu{72, 0, 9};
inline constexpr RadioMenu kAcc2InputMenu{73, 0, 9};
inline constexpr RadioMenu kAcc2OutputMenu{74, 0, 9};

}  // namespace radio

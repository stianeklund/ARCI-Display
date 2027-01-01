// The figures of the PWR and SWR meters, which also turn a value of the last transmission into words. Without LVGL.
#pragma once

namespace ui {

struct MeterMark {
    float at;          // Part of the bar
    const char *text;  // nullptr is the infinity sign
};

namespace meter_marks {

inline constexpr MeterMark kPower[] = {{0.2f, "10"}, {0.4f, "25"}, {0.6f, "50"}, {1.0f, "100"}};
inline constexpr MeterMark kSwr[] = {{0.03f, "1"}, {0.2f, "1.5"}, {0.4f, "2"}, {0.5f, "3"}, {1.0f, nullptr}};

}  // namespace meter_marks
}  // namespace ui

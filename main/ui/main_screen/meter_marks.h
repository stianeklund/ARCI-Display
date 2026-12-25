// The figures of each meter, and where its red part starts. As fractions of the bar, on the scale of the radio's own dots.
#pragma once

#include "main_screen/meter_scale.h"

namespace ui::meter_marks {

inline constexpr float kSignalHot = 0.5f, kPowerHot = 0.6f, kAlcHot = 0.7f, kCompressionHot = 0.73f, kSwrHot = 0.5f;

inline constexpr MeterScale::Mark kSignal[] = {{0.083f, "1"}, {0.183f, "3"}, {0.283f, "5"}, {0.383f, "7"},
                                               {0.483f, "9"}, {0.65f, "20"}, {0.85f, "40"}, {0.98f, "60"}};
inline constexpr MeterScale::Mark kPower[] = {{0.2f, "10"}, {0.4f, "25"}, {0.6f, "50"}, {1.0f, "100"}};
inline constexpr MeterScale::Mark kSwr[] = {{0.03f, "1"}, {0.2f, "1.5"}, {0.4f, "2"}, {0.5f, "3"}, {1.0f, nullptr}};
inline constexpr MeterScale::Mark kShortSwr[] = {{0.03f, "1"}, {0.5f, "3"}, {1.0f, nullptr}};  // For half the width

}  // namespace ui::meter_marks

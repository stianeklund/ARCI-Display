// The figures of each meter as fractions of the bar, and the last of its 30 dots that is blue. After that it is red.
#pragma once

#include "main_screen/meter_scale.h"

namespace ui::meter_marks {

inline constexpr int kSignalBlue = 15, kPowerBlue = 18, kAlcBlue = 21, kCompressionBlue = 22, kSwrBlue = 15;
constexpr float fraction(int dots) { return static_cast<float>(dots) / SegmentMeter::kDots; }

inline constexpr MeterScale::Mark kSignal[] = {{0.083f, "1"}, {0.183f, "3"}, {0.283f, "5"}, {0.383f, "7"},
                                               {0.483f, "9"}, {0.65f, "20"}, {0.85f, "40"}, {0.98f, "60"}};
inline constexpr MeterScale::Mark kPower[] = {{0.2f, "10"}, {0.4f, "25"}, {0.6f, "50"}, {1.0f, "100"}};
// With the name of the meter at the start
inline constexpr MeterScale::Mark kNamedSignal[] = {{0, "S"}, {0.083f, "1"}, {0.183f, "3"}, {0.283f, "5"}, {0.383f, "7"},
                                                    {0.483f, "9"}, {0.65f, "20"}, {0.85f, "40"}, {0.98f, "60"}};
inline constexpr MeterScale::Mark kNamedPower[] = {{0, "PWR"}, {0.2f, "10"}, {0.4f, "25"}, {0.6f, "50"}, {1.0f, "100"}};
inline constexpr MeterScale::Mark kSwr[] = {{0.03f, "1"}, {0.2f, "1.5"}, {0.4f, "2"}, {0.5f, "3"}, {1.0f, nullptr}};
inline constexpr MeterScale::Mark kShortSwr[] = {{0.03f, "1"}, {0.5f, "3"}, {1.0f, nullptr}};  // For half the width

}  // namespace ui::meter_marks

// All colors of the new UI.
#pragma once

#include <cstdint>

#include "lvgl.h"

namespace ui {

// The nearest color a 16-bit screen can show. LVGL cuts the low bits instead, which turns the
// blue-gray panels plain gray.
constexpr lv_color_t screen_color(uint32_t rgb) {
    const uint32_t r = ((rgb >> 16 & 255) * 31 + 127) / 255;
    const uint32_t g = ((rgb >> 8 & 255) * 63 + 127) / 255;
    const uint32_t b = ((rgb & 255) * 31 + 127) / 255;
    return lv_color_t{static_cast<uint8_t>(b << 3 | b >> 2), static_cast<uint8_t>(g << 2 | g >> 4),
                      static_cast<uint8_t>(r << 3 | r >> 2)};
}

namespace color {
inline constexpr lv_color_t kBackground = screen_color(0x000000);
inline constexpr lv_color_t kPanel = screen_color(0x111317);
inline constexpr lv_color_t kKey = screen_color(0x23272e);        // "raise" in the mockup
inline constexpr lv_color_t kLine = screen_color(0x2e333a);
inline constexpr lv_color_t kUnlit = screen_color(0x363b43);
inline constexpr lv_color_t kMeasure = screen_color(0x1a86e8);    // "meas"
inline constexpr lv_color_t kFilter = screen_color(0xd46ad0);     // "filt"
inline constexpr lv_color_t kFilterShade = screen_color(0x4a2c4c);  // Inside the outline of the filter
inline constexpr lv_color_t kOn = screen_color(0xf2a93b);
inline constexpr lv_color_t kOnInk = screen_color(0x000000);      // Text on top of kOn
inline constexpr lv_color_t kTransmit = screen_color(0xff4232);   // "tx"
inline constexpr lv_color_t kReceive = screen_color(0x55d884);    // "rx"
inline constexpr lv_color_t kValue = screen_color(0xffffff);      // "val"
inline constexpr lv_color_t kIdle = screen_color(0x969ca5);
inline constexpr lv_color_t kOff = screen_color(0x5f656e);
}  // namespace color

}  // namespace ui

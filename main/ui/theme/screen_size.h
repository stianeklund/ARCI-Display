// The new UI is laid out in logical units: always 480 high, 800 wide on the Sunton and 853.33 on the 1280x720 board.
#pragma once

#include "lvgl.h"
#include "sdkconfig.h"

namespace ui {

// kFrameMs: how often the screen is drawn. The 1280x720 panel scans at 55 Hz
#if CONFIG_IDF_TARGET_ESP32P4
inline constexpr int kScreenWidthPx = 1280;
inline constexpr int kScreenHeightPx = 720;
inline constexpr uint32_t kFrameMs = 18;
#else
inline constexpr int kScreenWidthPx = 800;
inline constexpr int kScreenHeightPx = 480;
inline constexpr uint32_t kFrameMs = 33;
#endif

inline constexpr float kHeight = 480.0f;
inline constexpr float kScale = kScreenHeightPx / kHeight;
inline constexpr float kWidth = kScreenWidthPx / kScale;
inline constexpr bool kWide = kScreenWidthPx > 1000;  // The design gives some parts more room on the wide screen

struct Point {
    float x, y;
};

struct Rect {
    float x, y, w, h;
};

constexpr int floor_px(float v) {
    const int i = static_cast<int>(v);
    return static_cast<float>(i) > v ? i - 1 : i;
}

constexpr int ceil_px(float v) { return -floor_px(-v); }

// Logical units to whole pixels. Every edge is rounded by itself, so neighbours never leave a gap.
// The extra 0.001 sends an edge on half a pixel up, also when the sum before it came out a little low.
constexpr int px(float v) { return floor_px(v * kScale + 0.501f); }

constexpr lv_area_t to_px(const Rect &r) {
    return {px(r.x), px(r.y), px(r.x + r.w) - 1, px(r.y + r.h) - 1};
}

}  // namespace ui

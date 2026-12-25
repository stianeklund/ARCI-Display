// The simulated display, the same for every test program.
#pragma once

#include <vector>

#include "sim.h"
#include "theme/screen_size.h"

// As large as on the board, so that LVGL cuts the drawing into the same strips
inline constexpr int kDrawBufferPx = ui::kWide ? 720 * 50 : 800 * 20;

inline lv_display_t *start_display() { return sim_init(ui::kScreenWidthPx, ui::kScreenHeightPx, kDrawBufferPx, true); }

// What the screen shows now
inline std::vector<uint16_t> picture() {
    const uint16_t *pixels = sim_pixels();
    return {pixels, pixels + ui::kScreenWidthPx * ui::kScreenHeightPx};
}

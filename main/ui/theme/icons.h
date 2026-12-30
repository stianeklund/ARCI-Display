// The small drawings of the design that follow the text beside them. The symbols are in the font.
#pragma once

#include <cstdint>

#include "theme/shape_mask.h"
#include "theme/typography.h"

namespace ui {

// The triangle after a word that opens something. y is the center of the capitals beside it
inline constexpr float kDownTriangleWidth = 11;
void make_down_triangle(ShapeMask &mask, float x, float y);

// The triangle on an arrow key, centered
enum class Side : uint8_t { Left, Right };
void make_arrow(ShapeMask &mask, float center_x, float center_y, Side side);

// The infinity sign of the SWR scale, centered, and its width
void make_infinity(ShapeMask &mask, float center_x, float center_y, TextSize size);
constexpr float infinity_width(TextSize size) { return static_cast<float>(size) * 0.95f; }

}  // namespace ui

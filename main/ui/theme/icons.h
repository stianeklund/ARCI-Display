// The small drawings of the design. Positions and sizes are the ones the mockup uses.
#pragma once

#include <cstdint>

#include "theme/shape_mask.h"
#include "theme/typography.h"

namespace ui {

enum class Icon : uint8_t { Gear, Lock, MainScreen, Meters, Display, Antennas, Cw, Audio, Macros, Cat };

// x and y are the top left corner of a square
void make_icon(ShapeMask &mask, Icon icon, float x, float y, float size);

// The triangle after a word that opens something: 11 wide, y is the centre of the capitals beside it
void make_down_triangle(ShapeMask &mask, float x, float y);

// The triangle on an arrow key, centred
enum class Side : uint8_t { Left, Right };
void make_arrow(ShapeMask &mask, float centre_x, float centre_y, Side side);

// The infinity sign of the SWR scale, centred, and its width
void make_infinity(ShapeMask &mask, float centre_x, float centre_y, TextSize size);
constexpr float infinity_width(TextSize size) { return static_cast<float>(size) * 0.95f; }

}  // namespace ui

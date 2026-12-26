#include "theme/icons.h"

namespace ui {

void make_down_triangle(ShapeMask &mask, float x, float y) {
    const Point corners[] = {{x, y - 3}, {x + 11, y - 3}, {x + 5.5f, y + 4}};
    mask.reset({x, y - 3, 11, 7});
    mask.add_polygon(corners, 3);
}

void make_arrow(ShapeMask &mask, float cx, float cy, Side side) {
    const float back = side == Side::Left ? 6 : -6;
    const Point corners[] = {{cx + back, cy - 9}, {cx + back, cy + 9}, {cx - back, cy}};
    mask.reset({cx - 6, cy - 9, 12, 18});
    mask.add_polygon(corners, 3);
}

void make_infinity(ShapeMask &mask, float cx, float cy, TextSize size) {
    const float radius = static_cast<float>(size) * 0.2f, line = static_cast<float>(size) * 0.12f;
    const float half_width = radius * 2.02f + line / 2, half_height = radius + line / 2;
    mask.reset({cx - half_width, cy - half_height, 2 * half_width, 2 * half_height});
    mask.add_ring({cx - radius * 1.02f, cy}, radius, line);
    mask.add_ring({cx + radius * 1.02f, cy}, radius, line);
}

}  // namespace ui

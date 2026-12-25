#include "theme/icons.h"

#include <cmath>
#include <numbers>

namespace ui {

void make_icon(ShapeMask &mask, Icon icon, float x, float y, float size) {
    const float u = size / 24;  // All icons are drawn on a grid of 24
    const auto box = [&](float left, float top, float w, float h) { mask.add_rect({x + left * u, y + top * u, w * u, h * u}); };
    const auto frame = [&](float left, float top, float w, float h, float t = 2.5f) {
        box(left, top, w, t);
        box(left, top + h - t, w, t);
        box(left, top, t, h);
        box(left + w - t, top, t, h);
    };
    const auto at = [&](float left, float top) { return Point{x + left * u, y + top * u}; };

    mask.reset({x, y, size, size});
    switch (icon) {
        case Icon::Gear:
            mask.add_ring(at(12, 12), 5.9f * u, 3 * u);  // 6 in the mockup, but a browser draws rings a little smaller
            for (int i = 0; i < 8; i++) {
                const float angle = i * std::numbers::pi_v<float> / 4, c = std::cos(angle), s = std::sin(angle);
                mask.add_line(at(12 + c * 6, 12 + s * 6), at(12 + c * 11, 12 + s * 11), 3.4f * u);
            }
            break;
        case Icon::Lock:
            frame(5, 11, 14, 10, 3);
            mask.add_arch(at(12, 11), 4.45f * u, 2.4f * u);  // 4.5 and 2.5, for the same reason
            break;
        case Icon::MainScreen:
            frame(2, 3, 20, 18);
            box(2, 8, 20, 2);
            box(2, 15, 20, 2);
            box(11, 3, 2, 6);
            break;
        case Icon::Meters:
            box(3, 14, 4, 7);
            box(10, 9, 4, 12);
            box(17, 3, 4, 18);
            break;
        case Icon::Display:
            frame(2, 4, 20, 13);
            box(8, 19, 8, 2.5f);
            break;
        case Icon::Antennas:
            box(10.7f, 4, 2.6f, 18);
            box(3, 3, 2.5f, 7);
            box(18.5f, 3, 2.5f, 7);
            box(3, 8.5f, 18, 2.5f);
            break;
        case Icon::Cw:
            box(2, 9, 6, 6);
            box(11, 9, 11, 6);
            break;
        case Icon::Audio: {
            const Point horn[] = {at(7, 8), at(13, 3), at(13, 21), at(7, 16)};
            box(2, 8, 5, 8);
            mask.add_polygon(horn, 4);
            box(16, 8, 2.5f, 8);
            box(20.5f, 5, 2.5f, 14);
            break;
        }
        case Icon::Macros:
            box(2, 5, 20, 2.5f);
            box(2, 11, 13, 2.5f);
            box(2, 17, 17, 2.5f);
            break;
        case Icon::Cat:
            box(3, 6, 18, 2.5f);
            box(3, 16, 18, 2.5f);
            box(14, 3, 3, 8.5f);
            box(7, 13, 3, 8.5f);
            break;
    }
}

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

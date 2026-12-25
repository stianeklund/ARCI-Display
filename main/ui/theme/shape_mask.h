// A small one-colour picture with smooth edges, made from simple shapes. Used for slopes, triangles and icons.
// Making it costs time; drawing it is one image. Keep it as a member of the widget that shows it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include "lvgl.h"
#include "theme/screen_size.h"

namespace ui {

class ShapeMask {
public:
    ShapeMask() = default;
    ShapeMask(const ShapeMask &) = delete;
    ShapeMask &operator=(const ShapeMask &) = delete;

    // Clears the mask and places it on the screen. Memory is only taken when it must grow.
    void reset(const Rect &bounds);

    void add_polygon(const Point *corners, size_t count);  // One piece in every row. Any direction
    void add_line(Point from, Point to, float width);      // Square ends, like a canvas line
    void add_ring(Point centre, float radius, float width);
    void add_arch(Point centre, float radius, float width);  // The upper half of a ring
    void add_rect(const Rect &rect);                         // On whole pixels, like Painter::rect

    const lv_area_t &area() const { return area_; }
    const lv_image_dsc_t *image() const { return empty() ? nullptr : &image_; }
    bool empty() const { return pixels_ == nullptr || image_.header.w == 0; }

private:
    struct Span {
        float left, right;  // Pixels. Nothing when left >= right
    };
    template <typename SpanAt>
    void add_rows(float top, float bottom, SpanAt span_at, int sign);
    void add_circle(Point centre, float radius, float bottom, int sign);

    std::unique_ptr<uint8_t[]> pixels_;
    size_t capacity_ = 0;
    lv_area_t area_ = {};
    lv_image_dsc_t image_ = {};
};

}  // namespace ui

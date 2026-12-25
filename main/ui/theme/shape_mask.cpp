#include "theme/shape_mask.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace ui {
namespace {
constexpr int kLinesPerRow = 8;  // Each pixel row is measured along this many lines
}

void ShapeMask::reset(const Rect &bounds) {
    area_ = {floor_px(bounds.x * kScale), floor_px(bounds.y * kScale), ceil_px((bounds.x + bounds.w) * kScale) - 1,
             ceil_px((bounds.y + bounds.h) * kScale) - 1};
    const int width = std::max<int>(0, lv_area_get_width(&area_));
    const int height = std::max<int>(0, lv_area_get_height(&area_));
    const size_t size = static_cast<size_t>(width) * height;
    if (size > capacity_) {
        pixels_.reset(new (std::nothrow) uint8_t[size]);
        capacity_ = pixels_ != nullptr ? size : 0;
    }
    if (pixels_ != nullptr) std::memset(pixels_.get(), 0, size);
    image_.header.magic = LV_IMAGE_HEADER_MAGIC;
    image_.header.cf = LV_COLOR_FORMAT_A8;
    image_.header.w = pixels_ != nullptr ? width : 0;
    image_.header.h = pixels_ != nullptr ? height : 0;
    image_.header.stride = image_.header.w;
    image_.data_size = size;
    image_.data = pixels_.get();
}

// Adds (or removes) the part of every pixel that lies between the left and right side of a shape
template <typename SpanAt>
void ShapeMask::add_rows(float top, float bottom, SpanAt span_at, int sign) {
    if (empty()) return;
    const int first = std::max<int>(floor_px(top), area_.y1);
    const int last = std::min<int>(ceil_px(bottom) - 1, area_.y2);
    const int width = image_.header.w;
    for (int y = first; y <= last; y++) {
        Span lines[kLinesPerRow];
        float outer_left = area_.x2 + 1, outer_right = area_.x1, inner_left = area_.x1, inner_right = area_.x2 + 1;
        int used = 0;
        for (int i = 0; i < kLinesPerRow; i++) {
            const float at = y + (i + 0.5f) / kLinesPerRow;
            Span line = at < top || at > bottom ? Span{0, 0} : span_at(at);
            line.left = std::max<float>(line.left, area_.x1) - area_.x1;
            line.right = std::min<float>(line.right, area_.x2 + 1) - area_.x1;
            if (line.left >= line.right) continue;
            lines[used++] = line;
            outer_left = std::min(outer_left, line.left);
            outer_right = std::max(outer_right, line.right);
            inner_left = std::max(inner_left, line.left);
            inner_right = std::min(inner_right, line.right);
        }
        if (used == 0) continue;
        uint8_t *row = pixels_.get() + static_cast<size_t>(y - area_.y1) * width;
        const int full_from = ceil_px(inner_left), full_to = floor_px(inner_right);
        const int end = std::min(ceil_px(outer_right), width);
        for (int x = std::max(0, floor_px(outer_left)); x < end; x++) {
            float covered = used;
            if (x < full_from || x >= full_to) {
                covered = 0;
                for (int i = 0; i < used; i++) {
                    covered += std::clamp(std::min<float>(lines[i].right, x + 1) - std::max<float>(lines[i].left, x), 0.0f, 1.0f);
                }
            }
            const int part = static_cast<int>(covered * 255 / kLinesPerRow + 0.5f);
            // Added shapes cover what is still free, like shapes painted over each other
            row[x] = static_cast<uint8_t>(sign > 0 ? row[x] + part * (255 - row[x]) / 255 : std::max(0, row[x] - part));
        }
    }
}

void ShapeMask::add_polygon(const Point *corners, size_t count) {
    if (count < 3) return;
    float top = corners[0].y, bottom = corners[0].y;
    for (size_t i = 1; i < count; i++) {
        top = std::min(top, corners[i].y);
        bottom = std::max(bottom, corners[i].y);
    }
    add_rows(top * kScale, bottom * kScale, [&](float y) {
        Span span = {1e9f, -1e9f};
        for (size_t i = 0; i < count; i++) {
            const Point a = corners[i], b = corners[(i + 1) % count];
            const float ay = a.y * kScale, by = b.y * kScale;
            if (y < std::min(ay, by) || y > std::max(ay, by) || ay == by) continue;
            const float x = (a.x + (b.x - a.x) * (y - ay) / (by - ay)) * kScale;
            span.left = std::min(span.left, x);
            span.right = std::max(span.right, x);
        }
        return span;
    }, 1);
}

void ShapeMask::add_line(Point from, Point to, float width) {
    const float dx = to.x - from.x, dy = to.y - from.y;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length == 0) return;
    const float nx = -dy / length * width / 2, ny = dx / length * width / 2;
    const Point corners[] = {{from.x + nx, from.y + ny}, {to.x + nx, to.y + ny}, {to.x - nx, to.y - ny}, {from.x - nx, from.y - ny}};
    add_polygon(corners, 4);
}

void ShapeMask::add_circle(Point centre, float radius, float bottom, int sign) {
    const float cx = centre.x * kScale, cy = centre.y * kScale, r = radius * kScale;
    add_rows(cy - r, bottom * kScale, [&](float y) {
        const float half = std::sqrt(std::max(0.0f, r * r - (y - cy) * (y - cy)));
        return Span{cx - half, cx + half};
    }, sign);
}

void ShapeMask::add_ring(Point centre, float radius, float width) {
    const float outer = radius + width / 2, inner = radius - width / 2;
    add_circle(centre, outer, centre.y + outer, 1);
    add_circle(centre, inner, centre.y + inner, -1);
}

void ShapeMask::add_arch(Point centre, float radius, float width) {
    add_circle(centre, radius + width / 2, centre.y, 1);
    add_circle(centre, radius - width / 2, centre.y, -1);
}

void ShapeMask::add_rect(const Rect &rect) {
    const lv_area_t area = to_px(rect);
    add_rows(area.y1, area.y2 + 1, [&](float) {
        return Span{static_cast<float>(area.x1), static_cast<float>(area.x2 + 1)};
    }, 1);
}

}  // namespace ui

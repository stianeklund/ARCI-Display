#include "settings/macro_cell.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "settings/text_lines.h"

namespace ui {
namespace {

constexpr float kLinePitch = 22;

bool same(const CellLine &a, const CellLine &b) {
    return std::strcmp(a.text, b.text) == 0 && a.x == b.x && a.y == b.y && a.style.size == b.style.size &&
           lv_color_eq(a.style.color, b.style.color) && a.style.align == b.style.align;
}

bool same(const CellContent &a, const CellContent &b) {
    return lv_color_eq(a.face, b.face) && a.count == b.count &&
           std::equal(a.lines.begin(), a.lines.begin() + a.count, b.lines.begin(),
                      [](const CellLine &one, const CellLine &other) { return same(one, other); });
}

}  // namespace

void CellContent::add(const char *text, float x, float y, const TextStyle &style) {
    if (count == static_cast<int>(lines.size())) return;
    CellLine &line = lines[count++];
    std::snprintf(line.text, sizeof line.text, "%s", text);
    line.x = x;
    line.y = y;
    line.style = style;
}

void add_macro_name(CellContent &content, const char *name, bool transmits, const MacroNameStyle &style) {
    static constexpr TextSize kSizes[] = {TextSize::k20, TextSize::k18, TextSize::k16};
    if (transmits) {
        const TextSize size = fitting_size(name, style.width, kSizes, std::size(kSizes));
        char text[sizeof(CellLine::text)];
        fit_text(name, style.width, size, text, sizeof text);
        content.add(text, style.x, style.y - 11, {.size = size, .color = style.ink});
        content.add("TRANSMITS", style.x, style.y + 13, {.size = TextSize::k16, .color = style.warning});
        return;
    }
    if (text_width(name, TextSize::k20) <= style.width) {
        content.add(name, style.x, style.y, {.size = TextSize::k20, .color = style.ink});
        return;
    }
    const TextLines lines = split_lines(name, style.width, TextSize::k18);
    const float first = style.y - (lines.count - 1) * kLinePitch / 2;
    for (int i = 0; i < lines.count; i++) {
        content.add(lines.text[i], style.x, first + i * kLinePitch, {.size = TextSize::k18, .color = style.ink});
    }
}

void MacroCell::create(lv_obj_t *parent, const Rect &face, const Rect &touch, int index, Callback<int> action) {
    face_ = face;
    index_ = index;
    action_ = action;
    create_part(parent, touch);
    set_action(Trigger::Press, {on_press, this});
}

void MacroCell::on_press(void *context) {
    const MacroCell &cell = *static_cast<MacroCell *>(context);
    cell.action_(cell.index_);
}

void MacroCell::show(const CellContent &content) {
    lv_obj_set_hidden(obj(), false);
    if (same(content, content_)) return;
    content_ = content;
    redraw(face_);
}

void MacroCell::show_nothing() { lv_obj_set_hidden(obj(), true); }

void MacroCell::draw(Painter &painter) const {
    painter.rect(face_, content_.face);
    for (int i = 0; i < content_.count; i++) {
        const CellLine &line = content_.lines[i];
        painter.text(line.text, line.x, line.y, line.style);
    }
}

}  // namespace ui

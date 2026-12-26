#include "settings/macro_keys.h"

#include <cstdio>

#include "settings/macros_layout.h"

namespace ui {
namespace {

using namespace macros_layout;

constexpr int kRows = kMacroPlaces / 2;
constexpr float kLabelWidth = 44;
constexpr float kCellWidth = (kContentWidth - kLabelWidth - kGap) / 2;
constexpr float kTop = kBarY + kBarHeight, kSpace = kBottom - kTop;
constexpr float kRowPitch = (kSpace - 28) / kRows;
constexpr float kCellHeight = kRowPitch - 4;
constexpr float kFirstRow = kTop + kSpace - kRows * kRowPitch + 4;
constexpr float kTitleY = kFirstRow - 14;
static_assert(kRowPitch >= 56 && kRowPitch <= 60);

constexpr float row_y(int row) { return kFirstRow + row * kRowPitch; }
constexpr float cell_x(int column) { return kContentX + kLabelWidth + column * (kCellWidth + kGap); }

}  // namespace

void MacroKeys::create(lv_obj_t *screen, Callback<int> choose) {
    create_part(screen, kBodyArea);
    for (int i = 0; i < kMacroPlaces; i++) {
        const Rect face = {cell_x(i / kRows), row_y(i % kRows), kCellWidth, kCellHeight};
        cells_[i].create(obj(), face, {face.x - kGap / 2, face.y - 2, face.w + kGap, kRowPitch}, i + 1, choose);
    }
}

void MacroKeys::show(const MacrosData &data) {
    for (int i = 0; i < kMacroPlaces; i++) {
        const MacroItem *macro = data.on_place(i + 1);
        const float x = cell_x(i / kRows) + 14, y = row_y(i % kRows) + kCellHeight / 2;
        CellContent content;
        if (macro != nullptr) {
            content.face = color::kKey;
            add_macro_name(content, macro->name, transmits(macro->command), {.x = x, .y = y, .width = kCellWidth - 24});
        } else if (data.known() && data.places[i] == 0) {  // Otherwise ARCI has not told yet what is here
            content.add("empty", x, y, {.size = TextSize::k18, .color = color::kIdle});
        }
        cells_[i].show(content);
    }
}

void MacroKeys::draw(Painter &painter) const {
    painter.text("PRESS", cell_x(0) + 14, kTitleY, {.size = TextSize::k16, .color = color::kIdle});
    painter.text("HOLD", cell_x(1) + 14, kTitleY, {.size = TextSize::k16, .color = color::kIdle});
    for (int row = 0; row < kRows; row++) {
        painter.text(place_name(row + 1), kContentX, row_y(row) + kCellHeight / 2,
                     {.size = TextSize::k24, .color = color::kOn, .weight = Weight::Wide});
    }
}

}  // namespace ui

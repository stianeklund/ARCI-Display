#include "settings/macro_places.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "settings/text_field.h"

namespace ui {
namespace {

constexpr float kMargin = 16;
constexpr int kColumns = kMacroPlaces / 2;

// Each place is straight above its key on the console, which has other distances than the screen
constexpr float kPitch = kWidth * 148 / 905, kCellWidth = kPitch - 13, kCellHeight = 76;
constexpr float kPaneY = 200;
constexpr float kRowsY[] = {204, 306};
constexpr const char *kRowNames[] = {"PRESS", "HOLD"};
constexpr TextSize kNameSizes[] = {TextSize::k18, TextSize::k16};
constexpr float kHintY = 445, kHintWidth = kWidth - 2 * kMargin - 160;
constexpr Rect kNoneKey = {kWidth - kMargin - 136, 418, 136, 54};

constexpr float centre_x(int column) { return kWidth * (88 + 148 * column) / 905; }

constexpr Rect face(int row, int column) {
    const float left = std::max(kMargin, centre_x(column) - kCellWidth / 2);
    const float right = std::min(kWidth - kMargin, centre_x(column) + kCellWidth / 2);
    return {left, kRowsY[row] + 20, right - left, kCellHeight};
}

}  // namespace

void MacroPlaceBox::create(lv_obj_t *parent, const Rect &box, Action action) {
    box_ = box;
    create_part(parent, {box.x, box.y - TextField::kReach, box.w, box.h + 2 * TextField::kReach});
    set_action(Trigger::Press, action);
}

void MacroPlaceBox::show(int place, const MacroItem *loser, bool focused) {
    TextLines replaces;
    if (loser != nullptr) {
        char text[48];
        std::snprintf(text, sizeof text, "replaces %s", loser->name);
        const float used = std::max(text_width(place_name(place), TextSize::k28), text_width("F-KEY", TextSize::k16));
        replaces = split_lines(text, box_.w - used - 40, TextSize::k16);
    }
    if (place == place_ && focused == focused_ && replaces.count == replaces_.count &&
        std::strcmp(replaces.text[0], replaces_.text[0]) == 0 && std::strcmp(replaces.text[1], replaces_.text[1]) == 0) {
        return;
    }
    place_ = place;
    focused_ = focused;
    replaces_ = replaces;
    redraw(box_);
}

void MacroPlaceBox::draw(Painter &painter) const {
    draw_field_box(painter, box_, "F-KEY", focused_);
    painter.text(place_name(place_), box_.x + 12, box_.y + 38,
                 {.size = TextSize::k28, .color = place_ != 0 ? color::kValue : color::kIdle});
    for (int i = 0; i < replaces_.count; i++) {
        painter.text(replaces_.text[i], box_.x + box_.w - 12, box_.y + 40 - (replaces_.count - 1 - i) * 21,
                     {.size = TextSize::k16, .align = Align::Right});
    }
}

void MacroPlaces::create(lv_obj_t *parent, Callback<int> choose) {
    choose_ = choose;
    create_part(parent, {0, kPaneY, kWidth, kHeight - kPaneY});
    for (int i = 0; i < kMacroPlaces; i++) {
        const int row = i / kColumns, column = i % kColumns;
        const Rect cell = face(row, column);
        cells_[i].create(obj(), cell, {centre_x(column) - kPitch / 2, cell.y - 4, kPitch, kCellHeight + 8}, i + 1, choose);
    }
    none_.create(obj(), kNoneKey);
    none_.set_text("NO F-KEY");
    none_.set_action(Trigger::Press, {on_none, this});
}

void MacroPlaces::show(const MacrosData &data, const MacroDraft &draft, const MacroItem *loser) {
    for (int i = 0; i < kMacroPlaces; i++) {
        const int row = i / kColumns, column = i % kColumns, place = i + 1;
        const Rect cell = face(row, column);
        const float x = cell.x + cell.w / 2, y = cell.y + 51;
        const bool chosen = place == draft.place;
        const MacroItem *other = data.on_place(place);
        // A macro that is moved leaves its old place empty
        const char *name = chosen ? draft.name : other != nullptr && other->id != draft.id ? other->name : "";
        CellContent content;
        content.face = chosen ? color::kOn : name[0] != 0 ? color::kKey : color::kPanel;
        content.add(place_name(column + 1), x, cell.y + 17,
                    {.size = TextSize::k20,
                     .color = chosen ? color::kOnInk : color::kOn,
                     .align = Align::Center,
                     .weight = Weight::Wide});
        if (name[0] != 0) {
            const Letters letters = fitting_letters(name, cell.w - 10, kNameSizes);
            const TextLines lines = split_lines(name, cell.w - 6, letters.size, letters.weight);
            for (int line = 0; line < lines.count; line++) {
                content.add(lines.text[line], x, y + (static_cast<float>(line) - (lines.count - 1) / 2.0f) * 19,
                            {.size = letters.size,
                             .color = chosen ? color::kOnInk : color::kValue,
                             .align = Align::Center,
                             .weight = letters.weight});
            }
        } else {
            content.add("empty", x, y, {.size = TextSize::k16, .color = color::kIdle, .align = Align::Center});
        }
        cells_[i].show(content);
    }
    none_.set_look(draft.place != 0 ? KeyLook::Plain : KeyLook::SelectedOff);

    char hint[sizeof hint_] = "Choose where this macro sits";
    if (loser != nullptr) {
        char rest[48], name[48];
        std::snprintf(rest, sizeof rest, " loses %s and will have no F-key", place_name(draft.place));
        fit_text(loser->name, kHintWidth - text_width(rest, TextSize::k18), TextSize::k18, name, sizeof name);
        std::snprintf(hint, sizeof hint, "%s%s", name, rest);
    }
    if (std::strcmp(hint, hint_) == 0) return;
    std::memcpy(hint_, hint, sizeof hint_);
    warning_ = loser != nullptr;
    redraw({kMargin, kHintY - 14, kHintWidth + 4, 28});
}

void MacroPlaces::draw(Painter &painter) const {
    for (int row = 0; row < 2; row++) {
        painter.text(kRowNames[row], kMargin, kRowsY[row] + 8, {.size = TextSize::k16, .color = color::kIdle});
    }
    painter.text(hint_, kMargin, kHintY, {.size = TextSize::k18, .color = warning_ ? color::kValue : color::kIdle});
}

}  // namespace ui

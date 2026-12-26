#include "settings/macro_list.h"

#include <algorithm>
#include <cstdio>

#include "settings/macros_layout.h"

namespace ui {
namespace {

using namespace macros_layout;

constexpr float kTop = kBarY + kBarHeight + 12, kSpace = kBottom - kTop;
constexpr float kCellWidth = (kContentWidth - kGap) / 2;
constexpr float kLowestPitch = 56, kHighestPitch = 68;
constexpr float kKeyHeight = 52, kKeysY = kBottom - kKeyHeight;
constexpr float kPageKeyWidth = 64;
constexpr Rect kPageNumber = {kRight - 132, kKeysY, 68, kKeyHeight};
constexpr Rect kMessage = {kContentX, kTop + kSpace / 2 - 45, kContentWidth, 30};

}  // namespace

MacroList::Layout MacroList::layout_for(int count) const {
    const int needed = std::max(4, (count + 1) / 2);
    const bool keys = choosing_ || needed > static_cast<int>((kSpace + 4) / kLowestPitch);
    const int rows = keys ? static_cast<int>((kSpace - 56) / kLowestPitch) : needed;
    const float space = keys ? kSpace - kKeyHeight - 12 : kSpace + 4;
    return {rows, std::clamp(space / static_cast<float>(rows), kLowestPitch, kHighestPitch)};
}

void MacroList::create(lv_obj_t *screen, bool choosing, Action action) {
    choosing_ = choosing;
    action_ = action;
    create_part(screen, kBodyArea);
    if (!choosing) return;
    constexpr float kKeyWidth = 144;
    no_macro_.create(obj(), {kContentX, kKeysY, kKeyWidth, kKeyHeight});
    no_macro_.set_text("NO MACRO");
    no_macro_.set_action(Trigger::Press, {on_no_macro, this});
    edit_.create(obj(), {kContentX + kKeyWidth + kGap, kKeysY, kKeyWidth, kKeyHeight});
    edit_.set_text("EDIT MACRO");
    edit_.set_action(Trigger::Press, {on_edit, this});
}

void MacroList::create_cells() {
    const int rows = layout_.rows;
    cells_ = std::make_unique<MacroCell[]>(2 * rows);
    shown_ = std::make_unique<uint8_t[]>(2 * rows);
    for (int i = 0; i < 2 * rows; i++) {
        const float x = kContentX + static_cast<float>(i / rows) * (kCellWidth + kGap);
        const float y = kTop + static_cast<float>(i % rows) * layout_.pitch;
        cells_[i].create(obj(), {x, y, kCellWidth, layout_.pitch - 4}, {x - kGap / 2, y - 2, kCellWidth + kGap, layout_.pitch}, i,
                         {on_cell, this});
    }
}

void MacroList::show(const MacrosData &data, uint8_t selected, int page) {
    link_ = data.link;
    selected_ = selected;
    const Layout layout = layout_for(data.count);
    if (layout != layout_) {
        layout_ = layout;
        create_cells();
    }
    const int per_page = 2 * layout.rows, pages = std::max(1, (data.count + per_page - 1) / per_page);
    const auto order = list_order(data);
    if (page == 0) {
        const auto end = order.begin() + data.count;
        const auto at = std::find_if(order.begin(), end, [&](uint8_t index) { return data.macros[index].id == selected; });
        page = at != end ? static_cast<int>(at - order.begin()) / per_page + 1 : 1;
    }
    page = std::clamp(page, 1, pages);
    for (int i = 0; i < per_page; i++) {
        const int at = (page - 1) * per_page + i;
        if (at >= data.count) {
            shown_[i] = 0;
            cells_[i].show_nothing();
            continue;
        }
        const MacroItem &macro = data.macros[order[at]];
        const bool chosen = macro.id == selected, on_air = transmits(macro.command);
        const char *place = place_name(macro.place);
        const float x = kContentX + static_cast<float>(i / layout.rows) * (kCellWidth + kGap);
        const float y = kTop + static_cast<float>(i % layout.rows) * layout.pitch + layout.pitch / 2 - 2;
        const lv_color_t ink = chosen ? color::kOnInk : color::kValue;
        CellContent content;
        content.face = chosen ? color::kOn : color::kKey;
        add_macro_name(content, macro.name, on_air,
                       {.x = x + 14,
                        .y = y,
                        .width = on_air ? kCellWidth - 26 : kCellWidth - 36 - text_width(place, TextSize::k16),
                        .ink = ink,
                        .warning = chosen ? color::kOnInk : color::kTransmit});
        // On the second line when there is one
        content.add(place, x + kCellWidth - 12, on_air ? y + 13 : y,
                    {.size = TextSize::k16,
                     .color = chosen ? color::kOnInk : macro.place != 0 ? color::kOn : color::kIdle,
                     .align = Align::Right});
        shown_[i] = macro.id;
        cells_[i].show(content);
    }
    const char *message = data.count > 0 ? "" : data.known() ? "No macros yet. NEW makes the first one" : "Waiting for ARCI";
    if (message != message_) {
        message_ = message;
        redraw(kMessage);
    }
    if (choosing_) {
        const KeyLook look = selected == 0 ? KeyLook::SelectedOff : KeyLook::Plain;
        no_macro_.set_look(link_ ? look : KeyLook::Dim);
        lv_obj_set_hidden(edit_.obj(), selected == 0);
    }
    show_pages(page, pages);
}

void MacroList::show_pages(int page, int pages) {
    if (pages > 1 && back_.obj() == nullptr) {
        back_.create(obj(), {kRight - 196, kKeysY, kPageKeyWidth, kKeyHeight});
        back_.set_sign(KeySign::Left);
        back_.set_action(Trigger::Press, {on_page<-1>, this});
        forward_.create(obj(), {kRight - kPageKeyWidth, kKeysY, kPageKeyWidth, kKeyHeight});
        forward_.set_sign(KeySign::Right);
        forward_.set_action(Trigger::Press, {on_page<1>, this});
    }
    if (back_.obj() != nullptr) {
        lv_obj_set_hidden(back_.obj(), pages < 2);
        lv_obj_set_hidden(forward_.obj(), pages < 2);
        back_.set_look(page > 1 ? KeyLook::Plain : KeyLook::Dim, page > 1);
        forward_.set_look(page < pages ? KeyLook::Plain : KeyLook::Dim, page < pages);
    }
    if (page == page_ && pages == pages_) return;
    page_ = page;
    pages_ = pages;
    redraw(kPageNumber);
}

void MacroList::on_cell(void *context, int index) {
    const MacroList &list = *static_cast<MacroList *>(context);
    list.action_(Press::Macro, list.shown_[index]);
}

void MacroList::on_no_macro(void *context) {
    const MacroList &list = *static_cast<MacroList *>(context);
    list.action_(list.link_ ? Press::NoMacro : Press::Refused, list.selected_);
}

void MacroList::on_edit(void *context) {
    const MacroList &list = *static_cast<MacroList *>(context);
    list.action_(Press::Edit, list.selected_);
}

void MacroList::draw(Painter &painter) const {
    if (message_[0] != 0) {
        painter.text(message_, kMessage.x + kMessage.w / 2, kMessage.y + kMessage.h / 2,
                     {.size = TextSize::k20, .color = color::kIdle, .align = Align::Center});
    }
    if (pages_ < 2) return;
    char number[12];
    std::snprintf(number, sizeof number, "%d / %d", page_, pages_);
    painter.text(number, kRight - 98, kKeysY + kKeyHeight / 2, {.size = TextSize::k20, .align = Align::Center});
}

}  // namespace ui

#include "settings/macros_bar.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "settings/macros_layout.h"

namespace ui {
namespace {

using namespace macros_layout;

constexpr float kMiddle = kBarY + kBarHeight / 2;
constexpr float kCountX = kContentX + 284;

void create_key(Key &key, lv_obj_t *parent, float x, float width, const char *text, Action action) {
    key.create(parent, {x, kBarY, width, kBarHeight}, {x, kBarY - kReach, width, kBarHeight + 2 * kReach});
    key.set_text(text);
    key.set_action(Trigger::Press, action);
}

}  // namespace

void MacrosBar::create(lv_obj_t *screen, MacrosView view, int place, Callback<Press> action) {
    view_ = view;
    place_ = place;
    action_ = action;
    create_part(screen, kBarArea);
    create_key(new_, obj(), kRight - 88, 88, "NEW", {on_new, this});
    if (view == MacrosView::Choose) {
        create_key(cancel_, obj(), kContentX, 88, "CANCEL", {on_key<Press::Cancel>, this});
    } else {
        create_key(keys_, obj(), kContentX, 112, "F-KEYS", {on_key<Press::Keys>, this});
        create_key(all_, obj(), kContentX + 116, 152, "ALL MACROS", {on_key<Press::All>, this});
    }
}

void MacrosBar::on_new(void *context) {
    const MacrosBar &bar = *static_cast<MacrosBar *>(context);
    bar.action_(bar.link_ ? Press::New : Press::Refused);
}

void MacrosBar::show(MacrosView view, const MacrosData &data) {
    view_ = view;
    link_ = data.link;
    const bool room = data.free_id != 0;
    new_.set_look(room && link_ ? KeyLook::Plain : KeyLook::Dim, room);
    if (view == MacrosView::Choose) return;
    keys_.set_look(view == MacrosView::Keys ? KeyLook::Selected : KeyLook::Plain);
    all_.set_look(view == MacrosView::All ? KeyLook::Selected : KeyLook::Plain);
    char text[sizeof count_] = "";
    if (view == MacrosView::All) {
        if (data.known()) std::snprintf(text, sizeof text, "%d of %d", data.count, kMacrosMax);
    } else {
        const auto without = std::count_if(data.macros.begin(), data.macros.begin() + data.count,
                                           [](const MacroItem &macro) { return macro.place == 0; });
        if (without > 0) std::snprintf(text, sizeof text, "%d not on an F-key", static_cast<int>(without));
    }
    if (std::strcmp(text, count_) == 0) return;
    std::memcpy(count_, text, sizeof count_);
    redraw({kCountX - 2, kBarY, kRight - 88 - kCountX, kBarHeight});
}

void MacrosBar::draw(Painter &painter) const {
    if (view_ != MacrosView::Choose) {
        painter.text(count_, kCountX, kMiddle, {.size = TextSize::k18, .color = color::kIdle});
        return;
    }
    const char *place = place_name(place_);
    const float x = kContentX + 104, next = x + 14 + text_width(place, TextSize::k24);
    painter.text(place, x, kMiddle, {.size = TextSize::k24, .color = color::kOn});
    painter.text("Choose a macro", next, kMiddle - 11, {.size = TextSize::k18});
    painter.text("If it is on another F-key, it moves here", next, kMiddle + 12, {.size = TextSize::k16, .color = color::kIdle});
}

}  // namespace ui

#include "settings/macros_bar.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "settings/macros_layout.h"

namespace ui {
namespace {

using namespace macros_layout;

constexpr float kMiddle = kBarY + kBarHeight / 2;
constexpr float kNewX = kRight - 88, kRefreshWidth = 112, kRefreshX = kNewX - 4 - kRefreshWidth;
constexpr float kCountX = kContentX + 280;
constexpr float kCancelWidth = 100;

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
    create_key(new_, obj(), kNewX, 88, "NEW", {on_change<Press::New>, this});
    if (view == MacrosView::Choose) {
        create_key(cancel_, obj(), kContentX, kCancelWidth, "CANCEL", {on_key<Press::Cancel>, this});
    } else {
        create_key(refresh_, obj(), kRefreshX, kRefreshWidth, "REFRESH", {on_change<Press::Refresh>, this});
        create_key(keys_, obj(), kContentX, 112, "F-KEYS", {on_key<Press::Keys>, this});
        create_key(all_, obj(), kContentX + 116, 156, "ALL MACROS", {on_key<Press::All>, this});
    }
}

template <MacrosBar::Press kPress>
void MacrosBar::on_change(void *context) {
    const MacrosBar &bar = *static_cast<MacrosBar *>(context);
    bar.action_(bar.link_ ? kPress : Press::Refused);
}

void MacrosBar::show(MacrosView view, const MacrosData &data) {
    view_ = view;
    link_ = data.link;
    const bool room = data.free_id != 0;
    new_.set_look(room && link_ ? KeyLook::Plain : KeyLook::Dim, room);
    if (view == MacrosView::Choose) return;
    refresh_.set_look(link_ && !data.asking ? KeyLook::Plain : KeyLook::Dim, !data.asking);
    keys_.set_look(view == MacrosView::Keys ? KeyLook::Selected : KeyLook::Plain);
    all_.set_look(view == MacrosView::All ? KeyLook::Selected : KeyLook::Plain);
    char text[sizeof count_] = "";
    if (view == MacrosView::All) {
        if (data.known()) std::snprintf(text, sizeof text, "%d of %d", data.count, kMacrosMax);
    } else {
        const auto without = std::count_if(data.macros.begin(), data.macros.begin() + data.count,
                                           [](const MacroItem &macro) { return macro.place == 0; });
        if (without > 0) std::snprintf(text, sizeof text, "%d more", static_cast<int>(without));
    }
    if (std::strcmp(text, count_) == 0) return;
    std::memcpy(count_, text, sizeof count_);
    redraw({kCountX - 2, kBarY, kRefreshX - kCountX, kBarHeight});
}

void MacrosBar::draw(Painter &painter) const {
    if (view_ != MacrosView::Choose) {
        painter.text(count_, kCountX, kMiddle, {.size = TextSize::k18, .color = color::kIdle, .weight = Weight::Medium});
        return;
    }
    const char *place = place_name(place_);
    const float x = kContentX + kCancelWidth + 16, next = x + 14 + text_width(place, TextSize::k24, Weight::Wide);
    painter.text(place, x, kMiddle, {.size = TextSize::k24, .color = color::kOn, .weight = Weight::Wide});
    painter.text("Choose a macro", next, kMiddle - 11, {.size = TextSize::k18, .weight = Weight::Wide});
    painter.text("If it is on another F-key, it moves here", next, kMiddle + 12,
                 {.size = TextSize::k16, .color = color::kIdle, .weight = Weight::Medium});
}

}  // namespace ui

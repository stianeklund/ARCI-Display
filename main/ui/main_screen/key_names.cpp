#include "main_screen/key_names.h"

#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr const char *kKeys[] = {"F1", "F2", "F3", "F4", "F5", "F6"};
constexpr float kCellWidth = kWidth * 148 / 905;  // The keys of the console, seen from the screen
constexpr float kNameWidth = kCellWidth - 14;
constexpr float kNameY = kKeyNamesY + 19;

constexpr float centre_x(int key) { return kWidth * (88 + 148 * key) / 905; }
constexpr Rect name_area(int key) { return {centre_x(key) - kNameWidth / 2 - 2, kNameY - 13, kNameWidth + 4, 26}; }

}  // namespace

void KeyNames::create(lv_obj_t *screen) {
    create_part(screen, {0, kKeyNamesY, kWidth, kHeight - kKeyNamesY});
    lv_obj_set_style_bg_color(obj(), color::kPanel, 0);
    lv_obj_set_style_bg_opa(obj(), LV_OPA_COVER, 0);
}

void KeyNames::show(const KeyNamesValues &values) {
    // One area instead of one for each name
    const bool off = values.radio == RadioState::Off, link_lost = values.radio == RadioState::NoLink;
    if (off != radio_off_ || link_lost != link_lost_) redraw();
    radio_off_ = off;
    link_lost_ = link_lost;
    if (off) return;
    for (size_t i = 0; i < names_.size(); i++) {
        const bool named = values.names[i] != nullptr && values.names[i][0] != 0;
        Name name;
        fit_text(named ? values.names[i] : kKeys[i], kNameWidth, TextSize::k18, name.text, sizeof name.text);
        name.x = centre_x(i) - text_width(name.text, TextSize::k18) / 2;
        name.dim = link_lost || !named;
        if (std::strcmp(name.text, names_[i].text) == 0 && name.dim == names_[i].dim) continue;
        names_[i] = name;
        redraw(name_area(i));
    }
}

void KeyNames::draw(Painter &painter) const {
    if (radio_off_) return;
    painter.rect({0, kKeyNamesY, kWidth, 1}, color::kLine);
    for (int i = 0; i < static_cast<int>(names_.size()); i++) {
        if (i > 0) {
            const float divider = floor_px(centre_x(i) - kCellWidth / 2 + 0.5f);  // On a whole logical unit
            painter.rect({divider, kKeyNamesY + 9, 1, kHeight - kKeyNamesY - 18}, color::kLine);
        }
        if (!painter.visible(to_px(name_area(i)))) continue;
        painter.text(names_[i].text, names_[i].x, kNameY,
                     {.size = TextSize::k18, .color = names_[i].dim ? color::kOff : color::kValue});
    }
}

}  // namespace ui

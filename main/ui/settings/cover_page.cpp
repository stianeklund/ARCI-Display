#include "settings/cover_page.h"

#include <cstdio>
#include <cstring>

#include "settings/layout.h"

namespace ui {
namespace {
using namespace settings_layout;
constexpr float kLeft = 16, kLeftOfMark = 82;
}  // namespace

void CoverPage::create_cover(lv_obj_t *screen, const char *title, float right) {
    create_part(screen, {0, 0, kWidth, kHeight});
    lv_obj_set_style_bg_color(obj(), color::kBackground, 0);
    lv_obj_set_style_bg_opa(obj(), LV_OPA_COVER, 0);
    lv_obj_set_clickable(obj(), true);
    head_.create(obj(), title, right);
}

void CoverPage::create_head_key(Key &key, float x, float width, const char *text, Action action) {
    key.create(obj(), {x, 4, width, 48}, {x, 0, width, 56});
    key.set_text(text);
    key.set_action(Trigger::Press, action);
}

void CoverPage::Head::create(lv_obj_t *parent, const char *title, float right) {
    std::snprintf(title_, sizeof title_, "%s", title);
    right_ = right;
    create_part(parent, {0, 0, kWidth, kHeaderHeight});
}

void CoverPage::Head::show(StateMark mark) {
    if (mark == mark_) return;
    mark_ = mark;
    redraw({kLeft, 0, right_ - kLeft, kHeaderHeight - 1});
}

void CoverPage::Head::show_message(const char *message) {
    if (std::strncmp(message, message_, sizeof message_ - 1) == 0) return;
    std::snprintf(message_, sizeof message_, "%s", message);
    redraw({kLeft, 0, right_ - kLeft, kHeaderHeight - 1});
}

void CoverPage::Head::draw(Painter &painter) const {
    static constexpr TextSize kSizes[] = {TextSize::k22, TextSize::k18};
    painter.rect({0, 0, kWidth, kHeaderHeight}, color::kPanel);
    painter.rect({0, kHeaderHeight - 1, kWidth, 1}, color::kLine);
    draw_state_mark(painter, mark_);
    const bool title = message_[0] == 0;
    const float x = mark_ == StateMark::None ? kLeft : kLeftOfMark, width = right_ - x;
    const TextSize size = fitting_size(title ? title_ : message_, width, kSizes, std::size(kSizes), Weight::Wide);
    char text[sizeof title_ + 4];
    fit_text(title ? title_ : message_, width, size, text, sizeof text, Weight::Wide);
    painter.text(text, x, kTitleY, {.size = size, .color = title ? color::kValue : color::kOn, .weight = Weight::Wide});
}

}  // namespace ui

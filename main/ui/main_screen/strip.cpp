#include "main_screen/strip.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

constexpr uint32_t kIgnoreMs = 400;
constexpr float kCloseWidth = 112, kCloseX = kWidth - kCloseWidth;
constexpr float kCloseTextX = kCloseX + kCloseWidth / 2 - 4;
constexpr float kOptionY = kBottomRowY + 23, kOptionHeight = 68;
constexpr float kOptionsWidth = kCloseX - 14 - kMargin;
constexpr float kGap = 6, kTransmitGap = 18;
constexpr float kLabelMargin = 10;  // Both sides together
constexpr TextSize kLabelSizes[] = {TextSize::k26, TextSize::k24, TextSize::k22, TextSize::k20, TextSize::k18};

}  // namespace

Strip::~Strip() {
    if (guard_end_ != nullptr) lv_timer_delete(guard_end_);
}

void Strip::create(lv_obj_t *screen, Callback<int> choose, Action close) {
    choose_ = choose;
    create_part(screen, {0, kBottomRowY, kWidth, kHeight - kBottomRowY});
    lv_obj_set_style_bg_color(obj(), color::kPanel, 0);
    lv_obj_set_style_bg_opa(obj(), LV_OPA_COVER, 0);
    // Between the options it takes the finger too. The keys below start a little higher than it
    lv_obj_set_clickable(obj(), true);
    lv_obj_set_ext_click_area(obj(), px(kBottomRowY) - px(kBottomTouchY));
    lv_obj_set_hidden(obj(), true);

    for (size_t i = 0; i < cells_.size(); i++) {
        cells_[i].create(obj(), static_cast<int>(i),
                         {[](void *strip, int option) { static_cast<Strip *>(strip)->on_touch(option); }, this});
    }
    close_.create(obj(), {kCloseX, kBottomRowY, kCloseWidth, kHeight - kBottomRowY});
    close_.set_action(Trigger::Press, close);
    lv_obj_set_clickable(close_.obj(), true);

    guard_.create(screen, {0, kBottomTouchY, kWidth, kHeight - kBottomTouchY});
    guard_end_ = lv_timer_create(
        [](lv_timer_t *timer) {
            lv_obj_set_clickable(static_cast<Strip *>(lv_timer_get_user_data(timer))->guard_.obj(), false);
            lv_timer_pause(timer);
        },
        kIgnoreMs, this);
    lv_timer_pause(guard_end_);
}

void Strip::show(const StripData &data) {
    const bool open = data.name[0] != 0;
    if (open) lay_out(data);
    if (std::strcmp(data.name, name_) == 0) return;
    std::snprintf(name_, sizeof name_, "%s", data.name);
    lv_obj_set_hidden(obj(), !open);
    redraw();
    ignore_touch();
}

void Strip::ignore_touch() {
    lv_obj_set_clickable(guard_.obj(), true);
    lv_timer_reset(guard_end_);
    lv_timer_resume(guard_end_);
}

void Strip::on_touch(int option) {
    if (!ignores_touch()) choose_(option);  // A finger can be lifted before LVGL sees that the guard has come
}

void Strip::lay_out(const StripData &data) {
    const auto exists = [](const StripOption &option) { return option.label != nullptr; };
    const auto count = std::count_if(data.options.begin(), data.options.end(), exists);
    const bool transmits = std::any_of(data.options.begin(), data.options.end(), [](const StripOption &o) { return o.transmits; });
    const float width = (kOptionsWidth - (transmits ? kTransmitGap : 0) - kGap * (count - 1)) / count;

    TextSize size = kLabelSizes[0];
    for (const StripOption &option : data.options) {
        if (exists(option)) size = std::min(size, fitting_size(option.label, width - kLabelMargin, kLabelSizes, std::size(kLabelSizes)));
    }
    float x = kMargin;
    for (size_t i = 0; i < cells_.size(); i++) {
        const StripOption &option = data.options[i];
        lv_obj_set_hidden(cells_[i].obj(), !exists(option));
        if (!exists(option)) continue;
        if (option.transmits) x += kTransmitGap;
        cells_[i].show(option, {x, kOptionY, width, kOptionHeight}, size);
        x += width + kGap;
    }
}

void Strip::draw(Painter &painter) const {
    painter.rect({0, kBottomRowY, kWidth, 3}, color::kOn);
    painter.rect({kCloseX - 1, kBottomRowY + 14, 1, 88}, color::kLine);
    painter.text(name_, kCloseTextX, kBottomRowY + 36, {.color = color::kOn, .align = Align::Center});
    painter.text("CLOSE", kCloseTextX, kBottomRowY + 76, {.size = TextSize::k20, .align = Align::Center});
}

}  // namespace ui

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
constexpr float kOptionsRight = kCloseX - 14;
constexpr float kGap = 6, kTransmitGap = 18;
constexpr float kExtraWidth = 104, kExtraGap = 3 * kGap, kExtraX = kOptionsRight - kExtraWidth;
constexpr float kTouchY = kBottomRowY + 3, kTouchHeight = kHeight - kTouchY;
constexpr TextSize kExtraSize = TextSize::k24;

struct Rows {
    int count;
    float y, height;  // Of the keys
};
constexpr Rows kOneRow = {1, kBottomRowY + 23, 68}, kTwoRows = {2, kBottomRowY + 10, 46};

constexpr Rect divider(float x) { return {x, kBottomRowY + 14, 1, 88}; }
constexpr Rect kExtraDivider = divider(kExtraX - kExtraGap / 2);

constexpr int kFKeyColumns = 3;
constexpr int columns_for(int options) { return options > 12 ? 7 : options > 8 ? 6 : options > 4 ? 4 : options; }

StripCell::Place place_of(const Rect &key, float touch_y, float touch_height, TextSize size) {
    return {key, {key.x - kGap / 2, touch_y, key.w + kGap, touch_height}, size};
}
constexpr float kLabelMargin = 10;  // Both sides together
constexpr TextSize kLabelSizes[] = {TextSize::k32, TextSize::k28, TextSize::k26, TextSize::k24,
                                    TextSize::k22, TextSize::k20, TextSize::k18};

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
    lv_obj_set_ext_click_area(obj(), px(kBottomRowY) - px(kCoverY));
    lv_obj_set_hidden(obj(), true);

    for (size_t i = 0; i < cells_.size(); i++) {
        cells_[i].create(obj(), static_cast<int>(i),
                         {[](void *strip, int option) { static_cast<Strip *>(strip)->on_touch(option); }, this});
    }
    close_.create(obj(), {kCloseX, kBottomRowY, kCloseWidth, kHeight - kBottomRowY});
    close_.set_action(Trigger::Press, close);
    lv_obj_set_clickable(close_.obj(), true);

    guard_.create(screen, {0, kCoverY, kWidth, kHeight - kCoverY});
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
    const bool moved = open && lay_out(data);
    if (std::strcmp(data.name, name_) == 0) {
        if (moved) ignore_touch();
        return;
    }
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

bool Strip::lay_out(const StripData &data) {
    const auto exists = [](const StripOption &option) { return option.label != nullptr; };
    const int count = static_cast<int>(std::count_if(data.options.begin(), data.options.end(), exists));
    const bool f_keys = data.options[0].f_key[0] != 0;
    const int columns = f_keys ? kFKeyColumns : columns_for(count);
    const Rows rows = count > columns ? kTwoRows : kOneRow;
    const bool extra = exists(data.extra);
    // F1 to F6 stand as on the console, whatever their macros do
    const bool apart = !f_keys && std::any_of(data.options.begin(), data.options.end(), [](const StripOption &o) { return o.transmits; });
    const float transmit_gap = apart ? kTransmitGap : 0;
    const float right = extra ? kExtraX - kExtraGap : kOptionsRight;
    const float width = (right - kMargin - transmit_gap - kGap * (columns - 1)) / columns;

    TextSize size = kLabelSizes[0];
    for (const StripOption &option : data.options) {
        if (!exists(option)) continue;
        size = std::min(size, fitting_size(option.label, width - kLabelMargin, kLabelSizes, std::size(kLabelSizes), Weight::Wide));
    }
    int place = 0;
    for (size_t i = 0; i < data.options.size(); i++) {
        const StripOption &option = data.options[i];
        lv_obj_set_hidden(cells_[i].obj(), !exists(option));
        if (!exists(option)) continue;
        const int column = place % columns, row = place / columns;
        const Rect key = {kMargin + column * (width + kGap) + (option.transmits ? transmit_gap : 0),
                          rows.y + row * (rows.height + kGap), option.wide ? 2 * width + kGap : width, rows.height};
        const float touch_height = kTouchHeight / rows.count;
        cells_[i].show(option, place_of(key, kTouchY + row * touch_height, touch_height, size));
        place++;
    }
    StripCell &extra_cell = cells_[StripData::kExtra];
    lv_obj_set_hidden(extra_cell.obj(), !extra);
    if (extra) {
        const float height = rows.count * (rows.height + kGap) - kGap;
        extra_cell.show(data.extra, place_of({kExtraX, rows.y, kExtraWidth, height}, kTouchY, kTouchHeight, kExtraSize));
    }

    if (extra != extra_) redraw(kExtraDivider);
    const bool moved = count != count_ || extra != extra_;
    count_ = count;
    extra_ = extra;
    return moved;
}

void Strip::draw(Painter &painter) const {
    painter.rect({0, kBottomRowY, kWidth, 3}, color::kOn);
    painter.rect(divider(kCloseX - 1), color::kLine);
    if (extra_) painter.rect(kExtraDivider, color::kLine);
    painter.text(name_, kCloseTextX, kBottomRowY + 36, {.color = color::kOn, .align = Align::Center, .weight = Weight::Wide});
    painter.text("CLOSE", kCloseTextX, kBottomRowY + 76,
                 {.size = TextSize::k20, .align = Align::Center, .weight = Weight::Wide});
}

}  // namespace ui

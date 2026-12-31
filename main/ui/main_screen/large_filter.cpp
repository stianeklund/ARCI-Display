#include "main_screen/large_filter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace ui {
namespace {

using namespace main_layout;
using Form = LargeFilterData::Form;
using Layout = LargeFilterLayout;

constexpr float kFrameWidth = kWidth - 112 - 1;  // Up to the line before CLOSE
constexpr float kSignX = kMargin + Layout::kKeysWidth + 14, kPlusX = kWidth - 112 - 20 - Layout::kSignWidth;
constexpr float kDeadZone = 3;                   // Before a finger that lies still starts to pull
constexpr const char *kFilterNames[] = {"A", "B"};
constexpr const char *kNotchNames[] = {"OFF", "AUTO", "MAN", "WIDE"};
constexpr int kAuto = 1, kManual = 2;

lv_color_t color_of(Layout::Ink ink) {
    switch (ink) {
        case Layout::Ink::Value: return color::kValue;
        case Layout::Ink::Idle: return color::kIdle;
        case Layout::Ink::On: break;
    }
    return color::kOn;
}

Rect area_of(const Layout::Line &line) { return {line.x - 8, line.top, 16, Layout::kBaseY + 14 - line.top}; }
Rect mark_at(float x) { return {x - 1, Layout::kTop - 7, 2, 7}; }

constexpr float kKeyGap = 6;

StripCell::Place filter_key(int number) {
    constexpr float kKeyWidth = (122 - kKeyGap) / 2;
    const float x = kMargin + number * (kKeyWidth + kKeyGap), touch_x = number == 0 ? 0 : x - kKeyGap / 2;
    return {{x, kBottomRowY + 44, kKeyWidth, 56},
            {touch_x, kBottomRowY + 40, x + kKeyWidth + kKeyGap / 2 - touch_x, kHeight - kBottomRowY - 40},
            TextSize::k32};
}

StripCell::Place listen_key() {
    constexpr float kX = Layout::kListenX, kWidth = Layout::kListenWidth;
    return {{kX, kBottomRowY + 44, kWidth, 56},
            {kX - 8, kBottomRowY + 40, kWidth + 8 + kKeyGap / 2, kHeight - kBottomRowY - 40},
            TextSize::k20};
}

// Two rows of two
StripCell::Place notch_key(int number) {
    constexpr float kKeyWidth = (Layout::kKeysWidth - kKeyGap) / 2, kTouchHeight = 54.5f;
    const float x = kMargin + number % 2 * (kKeyWidth + kKeyGap);
    const int row = number / 2;
    return {{x, kBottomRowY + 10 + row * 52, kKeyWidth, 46},
            {x - kKeyGap / 2, kBottomRowY + 3 + row * kTouchHeight, kKeyWidth + kKeyGap, kTouchHeight},
            TextSize::k20};
}

}  // namespace

void LargeFilter::create(lv_obj_t *screen, const Actions &actions) {
    actions_ = actions;
    create_part(screen, {0, kBottomRowY, kWidth, kHeight - kBottomRowY});
    lv_obj_move_to_index(obj(), -2);
    lv_obj_set_style_bg_color(obj(), color::kPanel, 0);
    lv_obj_set_style_bg_opa(obj(), LV_OPA_COVER, 0);
    // It takes the finger everywhere: the keys below it start a little higher
    lv_obj_set_clickable(obj(), true);
    lv_obj_set_ext_click_area(obj(), px(kBottomRowY) - px(kCoverY));
    lv_obj_add_event_cb(obj(), on_touch, LV_EVENT_ALL, this);
    lv_obj_set_hidden(obj(), true);
    create_keys();
}

void LargeFilter::create_keys() {
    for (int i = 0; i < kFilterKeys; i++) filter_keys_[i].create(obj(), i, actions_.choose_filter);
    listen_key_.create(obj(), 0, {[](void *filter, int) { static_cast<LargeFilter *>(filter)->actions_.listen(); }, this});
    for (int i = 0; i < kNotchKeys; i++) notch_keys_[i].create(obj(), i, actions_.choose_notch);
    const auto create_sign = [this](Key &key, float x, KeySign sign) {
        key.create(obj(), {x, kBottomRowY + 23, Layout::kSignWidth, 68}, {x, kBottomRowY + 3, Layout::kSignWidth, 108});
        key.set_sign(sign);
    };
    create_sign(minus_, kSignX, KeySign::Minus);
    create_sign(plus_, kPlusX, KeySign::Plus);
    minus_.set_repeating_action({step_notch<-1>, this});
    plus_.set_repeating_action({step_notch<1>, this});
}

void LargeFilter::show_keys(bool other_form) {
    if (other_form) {
        for (StripCell &key : filter_keys_) lv_obj_set_hidden(key.obj(), data_.form != Form::Filter);
        for (StripCell &key : notch_keys_) lv_obj_set_hidden(key.obj(), data_.form != Form::Notch);
        for (Key *key : {&minus_, &plus_}) lv_obj_set_hidden(key->obj(), data_.form != Form::Notch);
    }
    for (int i = 0; i < kFilterKeys; i++) {
        filter_keys_[i].show({.label = kFilterNames[i], .chosen = data_.filter == i}, filter_key(i));
    }
    lv_obj_set_hidden(listen_key_.obj(), data_.form != Form::Filter || !data_.listen);
    if (data_.listen) listen_key_.show({.label = "LISTEN", .chosen = *data_.listen}, listen_key());
    for (int i = 0; i < kNotchKeys; i++) {
        notch_keys_[i].show({.label = kNotchNames[i],
                             .chosen = data_.notch == i,
                             .available = i != kAuto || data_.auto_notch,
                             .marked = data_.marked == i},
                            notch_key(i));
    }
    const bool manual = data_.notch >= kManual && data_.notch_hz > 0;
    for (Key *key : {&minus_, &plus_}) key->set_look(manual ? KeyLook::Plain : KeyLook::Dim, manual);
}

void LargeFilter::show(const LargeFilterData &data) {
    if (data == data_) return;
    const LargeFilterData old_data = data_;
    const LargeFilterLayout old = layout_;
    data_ = data;
    layout_ = LargeFilterLayout::of(data);

    const bool other_form = data.form != old_data.form, other_way = data.mirrored != old_data.mirrored;
    if (pull_.zone.handle != FilterHandle::None) {
        const auto same = [this](const Layout::Zone &zone) { return zone.handle == pull_.zone.handle; };
        if (other_form || std::ranges::none_of(layout_.touch(), same)) let_go();
    }

    show_keys(other_form);
    // The key LISTEN moves the start of the ruler, and the outline of the radio's filter is as wide as the ruler
    const bool whole_ruler = data.ruler != old_data.ruler || data.solid != old_data.solid || data.known() != old_data.known() ||
                             layout_.left != old.left || layout_.radio_from != old.radio_from || layout_.radio_to != old.radio_to;
    make_shapes(old, other_form || other_way || whole_ruler);
    if (other_way && !other_form) {
        redraw();
        return;
    }
    if (other_form) {
        lv_obj_set_hidden(obj(), data.form == Form::Closed);
        place(obj(), {0, kBottomRowY, data.form == Form::Knob ? kWidth : kFrameWidth, kHeight - kBottomRowY});
        redraw();
        if (data.form == Form::Knob || old_data.form == Form::Knob) actions_.ignore_touch();
        return;
    }
    if (whole_ruler) {
        const float from = std::min(layout_.left, old.left) - 10;
        redraw({from, Layout::kTop - 8, layout_.right - from + 10, Layout::kBaseY + 38 - (Layout::kTop - 8)});
    }
    redraw_changes(old);
}

void LargeFilter::make_shapes(const Layout &old, bool all) {
    const Layout &now = layout_;
    if (data_.known() && (all || now.low != old.low || now.high != old.high)) {
        shape_.set({now.low, Layout::kTop, now.high - now.low, Layout::kBaseY - Layout::kTop}, now.slope, data_.solid);
    }
    for (size_t i = 0; i < grips_.size(); i++) {
        const float x = now.lines[i].x, y = Layout::kBaseY;
        if (!now.lines[i].shown || (!all && old.lines[i].shown && x == old.lines[i].x)) continue;
        const Point corners[] = {{x - 7, y + 14}, {x + 7, y + 14}, {x, y + 3}};
        grips_[i].reset({x - 7, y + 3, 14, 11});
        grips_[i].add_polygon(corners, std::size(corners));
    }
}

void LargeFilter::redraw_changes(const Layout &old) {
    const Layout &now = layout_;
    const auto redraw_body = [this](float a, float b, float c, float d) {
        const float from = std::min({a, b, c, d}) - 2, to = std::max({a, b, c, d}) + 2;
        redraw({from, Layout::kTop - 2, to - from, Layout::kBaseY - Layout::kTop + 4});
    };
    if (now.low != old.low || now.slope != old.slope) redraw_body(old.low, old.low + old.slope, now.low, now.low + now.slope);
    if (now.high != old.high || now.slope != old.slope) redraw_body(old.high, old.high - old.slope, now.high, now.high - now.slope);
    if (now.gap_from != old.gap_from || now.gap_to != old.gap_to) {
        redraw_body(old.gap_from, old.gap_to, old.gap_from, old.gap_to);
        redraw_body(now.gap_from, now.gap_to, now.gap_from, now.gap_to);
    }
    if (now.mark != old.mark) {
        for (const float x : {old.mark, now.mark}) {
            if (x > 0) redraw(mark_at(x));
        }
    }
    for (size_t i = 0; i < now.lines.size(); i++) {
        if (now.lines[i] == old.lines[i]) continue;
        for (const Layout::Line &line : {old.lines[i], now.lines[i]}) {
            if (line.shown) redraw(area_of(line));
        }
    }
    for (size_t i = 0; i < now.labels.size(); i++) {
        if (now.labels[i] == old.labels[i]) continue;
        for (const Layout::Label &label : {old.labels[i], now.labels[i]}) {
            if (label.text[0] != 0) redraw(label.area());
        }
    }
}

// ---- Touch

void LargeFilter::on_touch(lv_event_t *event) {
    LargeFilter &filter = *static_cast<LargeFilter *>(lv_event_get_user_data(event));
    const lv_event_code_t code = lv_event_get_code(event);
    // Reset: LVGL forgets the finger, for example when the display goes dark
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET) {
        filter.let_go();
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_point_t finger;
        lv_indev_get_point(lv_event_get_indev(event), &finger);
        const float x = (static_cast<float>(finger.x) + 0.5f) / kScale;
        code == LV_EVENT_PRESSED ? filter.press(x) : filter.pull(x);
    }
}

void LargeFilter::press(float x) {
    for (const Layout::Zone &zone : layout_.touch()) {
        if (x < zone.left || x >= zone.right) continue;
        pull_ = {.zone = zone, .from_x = x};
        actions_.hold(pull_.zone.handle);
        return;
    }
}

void LargeFilter::pull(float x) {
    if (pull_.zone.handle == FilterHandle::None) return;
    // Towards higher tones, which is to the left in a mirrored picture
    const float distance = layout_.mirrored ? pull_.from_x - x : x - pull_.from_x, factor = pull_.zone.factor;
    pull_.moved |= std::abs(distance) > kDeadZone;
    if (!pull_.moved) return;
    const float units_per_hz = (layout_.right - layout_.left) / static_cast<float>(layout_.ruler.to_hz - layout_.ruler.from_hz);
    actions_.pull(factor < 0 ? -distance : distance, units_per_hz / std::abs(factor));
}

void LargeFilter::let_go() {
    if (pull_.zone.handle == FilterHandle::None) return;
    pull_ = {};
    actions_.release();
}

// ---- Drawing

void LargeFilter::draw_ruler(Painter &painter) const {
    const Layout &at = layout_;
    if (!painter.visible(to_px({at.left - 10, Layout::kBaseY, at.right - at.left + 20, 38}))) return;
    const bool draw_labels = painter.visible(to_px({at.left - 10, Layout::kBaseY + 14, at.right - at.left + 20, 24}));
    const LargeFilterData::Ruler &ruler = at.ruler;
    const float zero = at.place(0), end = at.place(static_cast<float>(ruler.to_hz)), y = Layout::kBaseY;
    painter.rect({std::min(zero, end), y, std::abs(end - zero), 2}, color::kIdle);
    const int first = (std::max(0, ruler.from_hz) + ruler.minor_hz - 1) / ruler.minor_hz * ruler.minor_hz;
    for (int hz = first; hz <= ruler.to_hz; hz += ruler.minor_hz) {
        const float x = at.place(static_cast<float>(hz));
        const bool major = hz % ruler.major_hz == 0;
        const float tick = at.mirrored ? std::max(at.left, x - 1) : std::min(at.right - 2, x - 1);
        painter.rect({tick, y, 2, major ? 12.0f : 6.0f}, major ? color::kIdle : color::kOff);
        if (!major || !draw_labels) continue;
        std::array<char, 8> text;
        std::snprintf(text.data(), text.size(), "%d", hz);
        const float half = text_width(text.data(), TextSize::k16) / 2, middle = std::clamp(x, at.left + half, at.right - half);
        if (std::abs(middle - x) > half + 1) continue;
        painter.text(text.data(), middle, y + 26, {.size = TextSize::k16, .color = color::kIdle, .align = Align::Center});
    }
}

void LargeFilter::draw(Painter &painter) const {
    const Layout &at = layout_;
    painter.rect({0, kBottomRowY, kWidth, 3}, color::kOn);
    draw_ruler(painter);
    if (at.radio_to > at.radio_from) {
        // The radio's filter is the wider one: a thin gray bracket, with a leg where an end of it is on the ruler
        constexpr float kRadioY = Layout::kTop - 5;
        painter.rect({at.radio_from, kRadioY, at.radio_to - at.radio_from, 2}, color::kIdle);
        bool left_end = data_.radio_low_hz >= at.ruler.from_hz, right_end = data_.radio_high_hz <= at.ruler.to_hz;
        if (at.mirrored) std::swap(left_end, right_end);
        if (left_end) painter.rect({at.radio_from, kRadioY, 2, Layout::kBaseY - kRadioY}, color::kIdle);
        if (right_end) painter.rect({at.radio_to - 2, kRadioY, 2, Layout::kBaseY - kRadioY}, color::kIdle);
    }
    if (data_.known()) shape_.draw(painter, color::kFilter);
    if (at.gap_to > at.gap_from) painter.rect({at.gap_from, Layout::kTop - 1, at.gap_to - at.gap_from, 19}, color::kPanel);
    if (at.mark > 0) painter.rect(mark_at(at.mark), color::kValue);
    for (size_t i = 0; i < at.lines.size(); i++) {
        const Layout::Line &line = at.lines[i];
        if (!line.shown) continue;
        const lv_color_t color = line.active || i == Layout::kNotch ? color::kOn : color::kValue;
        const float width = line.active ? 4 : 2;
        painter.rect({line.x - width / 2, line.top, width, Layout::kBaseY - line.top}, color);
        painter.mask(grips_[i], color);
    }
    for (const Layout::Label &label : at.labels) {
        painter.text(label.text.data(), label.x, label.y, {.size = label.size, .color = color_of(label.ink), .align = label.align, .weight = label.weight});
    }
}

}  // namespace ui

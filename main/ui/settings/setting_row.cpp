#include "settings/setting_row.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>

#include "remote_built.h"
#include "widgets/knob_mark.h"
#include "settings/layout.h"

namespace ui {
namespace {

using namespace settings_layout;

constexpr TextSize kValueSize = TextSize::k24, kInfoSize = TextSize::k22;
constexpr float kOptionMargin = 16;  // Both sides together
constexpr float kMaxKeyHeight = 56;
constexpr float kNarrowestKey = 74;  // For a finger
constexpr float kSliderValueGap = 18;
constexpr float kControlWidth = 2 * kUnit + kKeyGap;
constexpr float kLongControlWidth = 3 * kUnit + 2 * kKeyGap;
constexpr float kStepKeyWidth = std::clamp(kControlWidth * 0.26f, 56.0f, 72.0f);

// Four keys only fit beside the note with smaller letters
constexpr TextSize option_size(size_t count) { return count > 3 ? TextSize::k16 : TextSize::k18; }

float needed_width(const char *option, size_t count) {
    return text_width(option, option_size(count), Weight::Wide) + kOptionMargin;
}

// The keys share the control evenly, but a long text takes the room it needs from the others
OptionWidths share_control(std::span<const char *const> options, float control_width) {
    const size_t count = options.size();
    float room = control_width - kKeyGap * static_cast<float>(count - 1);
    size_t shared = count;  // Keys that have no width of their own
    OptionWidths widths = {};
    for (bool found = true; found && shared > 1;) {
        found = false;
        for (size_t i = 0; i < count; i++) {
            const float needed = needed_width(options[i], count);
            if (widths[i] != 0 || needed <= room / static_cast<float>(shared)) continue;
            widths[i] = needed;
            room -= needed;
            shared--;
            found = true;
            break;
        }
    }
    for (size_t i = 0; i < count; i++) {
        if (widths[i] == 0) widths[i] = room / static_cast<float>(shared);
    }
    return widths;
}

bool options_fit(std::span<const char *const> options, float control_width) {
    const OptionWidths widths = share_control(options, control_width);
    for (size_t i = 0; i < options.size(); i++) {
        if (widths[i] < std::max(kNarrowestKey, needed_width(options[i], options.size()))) return false;
    }
    return true;
}

// -1 is a value of its own where the range holds it, as in the gain of the waterfall
bool not_known(const RowSpec &spec, int value) { return value == kNotKnown && spec.range.min >= 0; }

}  // namespace

void value_text(const RowSpec &spec, const RowValue &value, char *out, size_t size) {
    const bool named = kRemoteBuilt && spec.type == RowType::List && value.text[0] != 0;  // A name the user gave
    if (spec.type == RowType::Button) {
        std::snprintf(out, size, "%s", spec.options[0]);
    } else if (spec.type == RowType::Info) {
        std::snprintf(out, size, "%s", value.text);
    } else if (not_known(spec, value.value)) {
        std::snprintf(out, size, "\u2013");
    } else if (named) {
        std::snprintf(out, size, "%s", value.text);
    } else if (spec.type == RowType::Step || spec.type == RowType::Slide) {
        spec.format(value.value, out, size);
    } else {
        const bool known = value.value >= 0 && value.value < static_cast<int>(spec.options.size());
        std::snprintf(out, size, "%s", known ? spec.options[value.value] : "");
    }
}

float control_width(const RowSpec &spec) {
    const bool wide = spec.type == RowType::Slide ||
                      (spec.type == RowType::Keys && !options_fit(spec.options, kControlWidth));
    return wide ? kLongControlWidth : kControlWidth;
}

OptionWidths option_widths(const RowSpec &spec) { return share_control(spec.options, control_width(spec)); }

void SettingRow::create(lv_obj_t *parent, float y, float height, const RowSpec &spec, int index, RowAction action) {
    spec_ = &spec;
    index_ = index;
    action_ = action;
    middle_ = y + height / 2;
    const float width = control_width(spec), key_height = std::min(kMaxKeyHeight, height - 8);
    control_ = {kContentX + kContentWidth - width, middle_ - key_height / 2, width, key_height};
    create_part(parent, {kContentX, y, kContentWidth, height});
    create_controls();
    show_controls();
}

void SettingRow::create_controls() {
    static constexpr void (*kOnKey[])(void *) = {on_key<0>, on_key<1>, on_key<2>, on_key<3>};
    static_assert(std::size(kOnKey) == kMostOptionKeys);
    const Rect &c = control_;
    switch (spec_->type) {
        case RowType::Keys: {
            const size_t count = spec_->options.size();
            const OptionWidths widths = option_widths(*spec_);
            keys_ = std::make_unique<Key[]>(count);
            float x = c.x;
            for (size_t i = 0; i < count; i++) {
                keys_[i].create(obj(), {x, c.y, widths[i], c.h});
                keys_[i].set_text(spec_->options[i], option_size(count));
                keys_[i].set_action(Trigger::Press, {kOnKey[i], this});
                x += widths[i] + kKeyGap;
            }
            break;
        }
        case RowType::List:
        case RowType::Step: {
            const bool list = spec_->type == RowType::List;
            keys_ = std::make_unique<Key[]>(2);
            keys_[0].create(obj(), {c.x, c.y, kStepKeyWidth, c.h});
            keys_[1].create(obj(), {c.x + c.w - kStepKeyWidth, c.y, kStepKeyWidth, c.h});
            keys_[0].set_sign(list ? KeySign::Left : KeySign::Minus);
            keys_[1].set_sign(list ? KeySign::Right : KeySign::Plus);
            for (int i = 0; i < 2; i++) {
                const Action action = {kOnKey[i], this};
                list ? keys_[i].set_action(Trigger::Press, action) : keys_[i].set_repeating_action(action);
            }
            break;
        }
        case RowType::Slide:
            slider_ = std::make_unique<Slider>();
            slider_->create(obj(), {c.x, c.y, c.w - slider_value_width() - kSliderValueGap, c.h}, spec_->range);
            slider_->set_action({on_slide, this});
            break;
        case RowType::Button:
            keys_ = std::make_unique<Key[]>(1);
            keys_[0].create(obj(), c);
            keys_[0].set_text(spec_->options[0]);
            keys_[0].set_action(Trigger::Press, {on_key<0>, this});
            break;
        case RowType::Info: break;
    }
}

void SettingRow::show_controls() {
    const KeyLook plain = value_.reason == Reason::None ? KeyLook::Plain : KeyLook::Refused;
    switch (spec_->type) {
        case RowType::Keys:
            for (int i = 0; i < static_cast<int>(spec_->options.size()); i++) {
                const KeyLook chosen = i == 0 && spec_->first_is_off ? KeyLook::SelectedOff : KeyLook::Selected;
                keys_[i].set_look(value_.dead ? KeyLook::Dim : i == value_.value ? chosen : plain, !value_.dead);
            }
            break;
        case RowType::List:
        case RowType::Step:
            for (int i = 0; i < 2; i++) {
                const bool can = can_step(i == 0 ? -1 : 1);
                keys_[i].set_look(can ? plain : KeyLook::Dim, can);
            }
            break;
        case RowType::Slide:
            slider_->set_dim(value_.dead);
            slider_->set_value(value_.value);
            break;
        case RowType::Button:
            keys_[0].set_look(plain == KeyLook::Plain ? plain : KeyLook::Dim);
            break;
        case RowType::Info: break;
    }
}

void SettingRow::show(const RowValue &value) {
    if (value == value_) return;
    const RowValue old = value_;
    const char *old_note = note();
    value_ = value;
    // One area for all of it, because LVGL redraws the whole screen when too many places change at once
    if (old.dead != value.dead) redraw();
    if (old.reason != value.reason) redraw(control_);
    if (old.alarm != value.alarm || old_note != note() || old.note_version != value.note_version) redraw(name_area());
    const bool has_value = spec_->type != RowType::Keys && spec_->type != RowType::Button;
    if (has_value) redraw(value_area());
    show_controls();
}

void SettingRow::press(int key) {
    switch (spec_->type) {
        case RowType::Keys:
            if (key != value_.value) report(key);
            break;
        case RowType::List:
        case RowType::Step:
            if (can_step(key == 0 ? -1 : 1)) report(stepped(key == 0 ? -1 : 1));
            break;
        case RowType::Button: report(0); break;
        case RowType::Slide:
        case RowType::Info: break;
    }
}

Reason SettingRow::turn(int clicks, int speed) {
    if (value_.dead || clicks == 0) return Reason::None;
    int wanted = value_.value;
    switch (spec_->type) {
        case RowType::Keys:
        case RowType::List:
            if (not_known(*spec_, wanted)) return value_.reason;
            wanted = wrapped(wanted + clicks, static_cast<int>(spec_->options.size()));
            break;
        case RowType::Step:
        case RowType::Slide: {
            if (not_known(*spec_, wanted)) return value_.reason;
            const int direction = clicks > 0 ? 1 : -1;
            const int more = std::abs(clicks) * (spec_->type == RowType::Slide ? speed : 1) - 1;
            const auto &[min, max, step] = spec_->range;
            wanted = std::clamp(stepped(direction) + direction * more * step, min, max);
            break;
        }
        case RowType::Button:
        case RowType::Info: return Reason::None;
    }
    if (wanted != value_.value) report(wanted);
    return Reason::None;
}

void SettingRow::push() {
    if (spec_->type == RowType::Button && !value_.dead) press(0);
}

void SettingRow::report(int value) {
    action_(index_, value);
}

bool SettingRow::can_step(int direction) const {
    if (value_.dead || not_known(*spec_, value_.value)) return false;
    const bool list = spec_->type == RowType::List;
    const int first = list ? 0 : spec_->range.min;
    const int last = list ? static_cast<int>(spec_->options.size()) - 1 : spec_->range.max;
    return direction < 0 ? value_.value > first : value_.value < last;
}

// The next multiple of the step, also from a value between two of them
int SettingRow::stepped(int direction) const {
    if (spec_->type == RowType::List) return value_.value + direction;
    const auto &[min, max, step] = spec_->range;
    const int below = value_.value / step * step;
    const int next = direction > 0 ? below + step : below == value_.value ? below - step : below;
    return std::clamp(next, min, max);
}

Rect SettingRow::name_area() const { return {kContentX, middle_ - 26, control_.x - kContentX, 52}; }

// The highest value is the widest one. Rounded up, so that the end of the track does not depend on parts of a pixel
float SettingRow::slider_value_width() const {
    char widest[16];
    spec_->format(spec_->range.max, widest, sizeof widest);
    return std::ceil(text_width(widest, kValueSize, Weight::Wide));
}

Rect SettingRow::value_area() const {
    float left = control_.x, right = control_.x + control_.w;
    if (spec_->type == RowType::Slide) {
        left = right - slider_value_width() - 2;
    } else if (spec_->type != RowType::Info) {
        left += kStepKeyWidth;
        right -= kStepKeyWidth;
    }
    return {left, middle_ - 14, right - left, 30};
}

void SettingRow::draw(Painter &painter) const {
    const bool dead = value_.dead, info = spec_->type == RowType::Info;
    const bool has_note = note()[0] != 0;
    painter.text(spec_->label, kContentX, middle_ - (has_note ? 12 : 0),
                 {.size = TextSize::k20, .color = dead ? color::kOff : color::kValue, .weight = Weight::Wide});
    const lv_color_t note_color = dead ? color::kOff : value_.alarm && !info ? color::kTransmit : color::kIdle;
    painter.text(note(), kContentX, middle_ + 13, {.size = TextSize::k16, .color = note_color, .weight = Weight::Medium});

    const lv_color_t value_color = dead ? color::kOff : value_.reason != Reason::None ? color::kIdle : color::kValue;
    const float right = control_.x + control_.w;
    char text[24], shown[24];
    switch (spec_->type) {
        case RowType::List:
        case RowType::Step:
            value_text(*spec_, value_, text, sizeof text);
            // The name the user gave a profile may be longer than the room between the arrows
            fit_text(text, control_.w - 2 * kStepKeyWidth, kValueSize, shown, sizeof shown, Weight::Wide);
            painter.text(shown, control_.x + control_.w / 2, middle_,
                         {.size = kValueSize, .color = value_color, .align = Align::Center, .weight = Weight::Wide});
            break;
        case RowType::Slide:
            value_text(*spec_, value_, text, sizeof text);
            painter.text(text, right, middle_,
                         {.size = kValueSize, .color = value_color, .align = Align::Right, .weight = Weight::Wide});
            break;
        case RowType::Info:
            painter.text(value_.text, right, middle_,
                         {.size = kInfoSize,
                          .color = value_.alarm ? color::kTransmit : value_color,
                          .align = Align::Right,
                          .weight = Weight::Wide});
            break;
        case RowType::Keys:
        case RowType::Button: break;
    }
}

}  // namespace ui

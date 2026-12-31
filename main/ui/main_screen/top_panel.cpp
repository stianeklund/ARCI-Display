#include "main_screen/top_panel.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace main_layout;
using namespace top_layout;

constexpr Rect turned_line(MetersAtTop meters) {
    const bool large = meters == MetersAtTop::OneLarge;
    return {large ? half::kRightX : kRightX, kRuleY - 1, large ? half::kWidth : kRightWidth, 3};
}
}  // namespace

void TopPanel::create(lv_obj_t *parent, const Actions &actions) {
    open_filter_ = actions.open_filter;
    open_macros_ = actions.open_macros;
    lv_obj_t *panel = create_panel(parent, {0, 0, kWidth, kTopPanelHeight}, color::kPanel);
    clock_when_off_.create(panel, kMargin, kFirstLineY, kClockWidth,
                           {.size = kClockSize, .color = color::kIdle, .weight = kClockWeight});

    powered_ = create_panel(panel, {0, 0, kWidth, kRuleY + 2}, color::kPanel);
    create_panel(powered_, {kMargin, kRuleY, kRightEdge - kMargin, 1}, color::kLine);
    turned_line_ = create_panel(powered_, turned_line(MetersAtTop::Three), color::kOn);
    values_ = create_panel(powered_, {0, 0, kWidth, kRuleY - 1}, color::kPanel);

    gear_.create(panel, kGearX, kGearSize);
    gear_.set_action(Trigger::Press, actions.open_settings);
    set({});
}

MetersAtTop TopPanel::arranged() const {
    return std::holds_alternative<LargeMeterTop>(arrangement_) ? MetersAtTop::OneLarge : MetersAtTop::Three;
}

void TopPanel::arrange(MetersAtTop meters) {
    const bool same = arranged() == meters && arranged_at_top_ == frequency_at_top_;
    if (!std::holds_alternative<std::monostate>(arrangement_) && same) return;
    lv_obj_clean(values_);  // The parts notice that their objects are gone
    arranged_at_top_ = frequency_at_top_;
    if (meters == MetersAtTop::OneLarge) {
        arrangement_.emplace<LargeMeterTop>().create(values_, open_filter_, open_macros_, frequency_at_top_);
    } else {
        arrangement_.emplace<ThreeMetersTop>().create(values_, open_filter_, frequency_at_top_);
    }
    place(turned_line_, turned_line(meters));
}

void TopPanel::set(const TopPanelData &data) {
    const bool off = data.radio == RadioState::Off;
    arrange(data.meters_at_top);
    lv_obj_set_hidden(clock_when_off_.obj(), !off);
    lv_obj_set_hidden(powered_, off);
    // Under the frequency the line would look like a part of it
    lv_obj_set_hidden(turned_line_, data.radio == RadioState::NoLink || data.turned == nullptr || frequency_at_top_);
    lv_obj_set_clickable(gear_.obj(), off || !data.strip_open);
    if (!off && data.meters_at_top == MetersAtTop::OneLarge) {
        gear_.set_place(half::kGearX, half::kGearSize);
    } else {
        gear_.set_place(kGearX, kGearSize);
    }
    clock_when_off_.set(data.clock);
    set_taken(taken_);  // A new arrangement does not know it yet
    if (off) return;
    if (auto *large = std::get_if<LargeMeterTop>(&arrangement_)) large->set(data);
    if (auto *three = std::get_if<ThreeMetersTop>(&arrangement_)) three->set(data);
}

void TopPanel::set_meters(const MeterBlock::Values &meters) {
    if (auto *large = std::get_if<LargeMeterTop>(&arrangement_)) large->set_meters(meters);
    if (auto *three = std::get_if<ThreeMetersTop>(&arrangement_)) three->set_meters(meters);
}

void TopPanel::set_taken(const FieldTakes &taken) {
    taken_ = taken;
    if (auto *large = std::get_if<LargeMeterTop>(&arrangement_)) large->set_taken(taken);
    if (auto *three = std::get_if<ThreeMetersTop>(&arrangement_)) three->set_taken(taken);
}

}  // namespace ui

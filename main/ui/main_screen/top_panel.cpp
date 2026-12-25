#include "main_screen/top_panel.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace main_layout;
using namespace top_layout;

constexpr float kConnectedX = kFilterX - 16;  // A notch at the end of the filter needs this room
constexpr float kClockX = kRightX + 64, kClockWidth = 90;

MeterBlock::Mode meter_mode(const TopPanelData &data) {
    using Mode = MeterBlock::Mode;
    if (data.radio == RadioState::Transmit) return data.processor ? Mode::TransmitWithProcessor : Mode::Transmit;
    return data.radio == RadioState::NoLink ? Mode::NoLink : Mode::Receive;
}
}  // namespace

void TopPanel::create(lv_obj_t *parent, const Actions &actions) {
    panel_ = create_panel(parent, {0, 0, kWidth, kTopPanelHeight}, color::kPanel);
    clock_when_off_.create(panel_, main_layout::kMargin, kFirstLineY, kClockWidth, {.size = TextSize::k24, .color = color::kIdle});

    powered_ = create_panel(panel_, {0, 0, kWidth, kRuleY + 2}, color::kPanel);
    create_panel(powered_, {main_layout::kMargin, kRuleY, kWidth - 2 * main_layout::kMargin, 1}, color::kLine);
    turned_line_ = create_panel(powered_, {kRightX, kRuleY - 1, kRightWidth, 3}, color::kOn);
    meters_.create(powered_);

    connected_ = create_panel(powered_, {kConnectedX, 0, kWidth - kConnectedX, kRuleY - 1}, color::kPanel);
    filter_.create(connected_);
    filter_.set_action(Trigger::Press, actions.open_filter);
    clock_.create(connected_, kClockX, kFirstLineY, kClockWidth, {.size = TextSize::k24});
    levels_.create(connected_);

    mark_.create(powered_);
    gear_.create(panel_);
    gear_.set_action(Trigger::Press, actions.open_settings);
    set({});
}

void TopPanel::set(const TopPanelData &data) {
    const bool off = data.radio == RadioState::Off, lost = data.radio == RadioState::NoLink, transmit = data.radio == RadioState::Transmit;
    lv_obj_set_hidden(clock_when_off_.obj(), !off);
    lv_obj_set_hidden(powered_, off);
    lv_obj_set_hidden(connected_, lost);
    lv_obj_set_hidden(turned_line_, lost || data.turned == nullptr);
    lv_obj_set_clickable(filter_.obj(), !data.strip_open);
    lv_obj_set_clickable(gear_.obj(), off || !data.strip_open);

    clock_when_off_.set(data.clock);
    clock_.set(data.clock);
    if (off) return;
    meters_.set(meter_mode(data), data.meters);
    mark_.set(lost ? RadioMark::State::LinkLost : transmit ? RadioMark::State::Transmit : RadioMark::State::Receive);
    if (lost) return;
    FilterBox::Values filter = data.filter;
    filter.graph.dimmed = transmit && !data.large_filter_open;
    filter_.set(filter);
    levels_.set(data.gains, data.turned);
}

}  // namespace ui

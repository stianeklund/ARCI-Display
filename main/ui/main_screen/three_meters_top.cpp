#include "main_screen/three_meters_top.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;

constexpr float kConnectedX = kFilterX - 16;  // A notch at the end of the filter needs this room
constexpr float kShapeY = kLowerFiguresY - FilterGraph::kFigureY - kFilterHeight;  // It stands on the line of the SWR bar

MeterBlock::Mode meter_mode(const TopPanelData &data) {
    using Mode = MeterBlock::Mode;
    if (data.radio == RadioState::Transmit) return data.processor ? Mode::TransmitWithProcessor : Mode::Transmit;
    return data.radio == RadioState::NoLink ? Mode::NoLink : Mode::Receive;
}
}  // namespace

void ThreeMetersTop::create(lv_obj_t *parent, const Action &open_filter) {
    meters_.create(parent);

    connected_ = create_panel(parent, {kConnectedX, 0, kWidth - kConnectedX, kRuleY - 1}, color::kPanel);
    filter_.create(connected_, {.x = kFilterX, .width = kFilterWidth, .shape_y = kShapeY, .shape_height = kFilterHeight});
    filter_.set_action(Trigger::Press, open_filter);
    clock_.create(connected_, kClockX, main_layout::kFirstLineY, kClockWidth, {.size = kClockSize, .weight = kClockWeight});
    levels_.create(connected_);

    mark_.create(parent, kRightX);
}

void ThreeMetersTop::set(const TopPanelData &data) {
    const bool lost = data.radio == RadioState::NoLink;
    lv_obj_set_hidden(connected_, lost);
    meters_.set(meter_mode(data), data.meters);
    mark_.set(data.radio, data.remote_lost);
    clock_.set(data.clock);
    if (lost) return;
    lv_obj_set_clickable(filter_.obj(), !data.strip_open);
    FilterBox::Values filter = data.filter;
    filter.graph.dimmed = data.radio == RadioState::Transmit && !data.large_filter_open;
    filter.graph_hidden = data.tx_wave;
    filter_.set(filter);
    levels_.set(data.gains, data.turned);
}

}  // namespace ui

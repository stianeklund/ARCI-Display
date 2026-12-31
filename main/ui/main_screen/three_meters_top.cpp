#include "main_screen/three_meters_top.h"

#include "main_screen/top_layout.h"

namespace ui {
namespace {
using namespace top_layout;

constexpr float kConnectedX = kFilterX - 16;  // A notch at the end of the filter needs this room
// A turned value ends with the filter: nearer to the radio mark it reads as a part of the mark. The narrow screen needs
// the room up to the mark for the longest offset
constexpr float kTurnedRight = kWide ? kFilterX + kFilterWidth : kRightX - 8;
constexpr float kShapeY = kLowerFiguresY - FilterGraph::kFigureY - kFilterHeight;  // It stands on the line of the SWR bar

MeterBlock::Mode meter_mode(const TopPanelData &data) {
    using Mode = MeterBlock::Mode;
    if (data.radio == RadioState::Transmit) return data.processor ? Mode::TransmitWithProcessor : Mode::Transmit;
    return data.radio == RadioState::NoLink ? Mode::NoLink : Mode::Receive;
}
}  // namespace

void ThreeMetersTop::create(lv_obj_t *parent, const Action &open_filter, bool frequency_at_top) {
    frequency_at_top_ = frequency_at_top;
    meters_.create(parent);

    connected_ = create_panel(parent, {kConnectedX, 0, kWidth - kConnectedX, kRuleY - 1}, color::kPanel);
    FilterBox::Place filter = {.x = kFilterX, .width = kFilterWidth, .shape_y = kShapeY, .shape_height = kFilterHeight};
    if (frequency_at_top) filter.shape_height = 0;
    filter_.create(connected_, filter);
    filter_.set_action(Trigger::Press, open_filter);
    clock_.create(connected_, kClockX, main_layout::kFirstLineY, kClockWidth, {.size = kClockSize, .weight = kClockWeight});
    // Before the turned value below the clock, which covers it
    mute_.create(connected_, kRightEdge, kMuteY, kMuteWidth, kMuteStyle, "MUTE");
    if (frequency_at_top) {
        turned_line_.create(connected_, kFilterX, kTurnedRight, main_layout::kFirstLineY, TurnedLine::Form::NameAtStart);
    } else {
        levels_.create(connected_);
    }

    mark_.create(parent, kRightX);
}

void ThreeMetersTop::set(const TopPanelData &data) {
    const bool lost = data.radio == RadioState::NoLink;
    lv_obj_set_hidden(connected_, lost);
    mode_ = meter_mode(data);
    set_meters(data.meters);
    mark_.set(data.radio, data.remote_lost);
    clock_.set(data.clock);
    lv_obj_set_hidden(mute_.obj(), !data.muted);
    if (lost) return;
    lv_obj_set_clickable(filter_.obj(), !data.strip_open);
    FilterBox::Values filter = data.filter;
    filter.graph.dimmed = data.radio == RadioState::Transmit && !data.large_filter_open;
    filter_.set(filter);
    if (!frequency_at_top_) {
        levels_.set(data.turned);
        return;
    }
    turned_ = data.turned != nullptr;
    if (turned_) turned_line_.set(*data.turned);
    apply_row();
}

void ThreeMetersTop::set_taken(const FieldTakes &taken) {
    if (!frequency_at_top_ || taken == taken_) return;
    taken_ = taken;
    apply_row();
}

// A message goes before a turned value, and that before the second frequency
void ThreeMetersTop::apply_row() {
    filter_.show(!taken_.message && !turned_ && !taken_.second);
    turned_line_.show(turned_ && !taken_.message);
}

}  // namespace ui

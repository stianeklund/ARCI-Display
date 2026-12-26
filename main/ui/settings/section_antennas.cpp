#include "settings/section_antennas.h"

#include <algorithm>

#include "settings/layout.h"

namespace ui {
namespace {

using namespace settings_layout;

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr RowSpec kRow = {.label = "Use antenna switch", .options = kOffOn, .first_is_off = true};

constexpr const char *kConnectors[] = {"ANT 1", "ANT 2"};
constexpr int kColumns = 2;
constexpr float kGap = 8;
constexpr float kKeyWidth = (kContentWidth - kGap) / kColumns;
constexpr float kSwitchKeyHeight = 74, kConnectorHeight = 96;
constexpr uint32_t kIgnoreMs = 400;  // As a strip of the main screen
constexpr float kLineY = 392, kRowY = 396, kRowHeight = 80;

KeyLook look(bool chosen, bool available, Reason reason) {
    if (chosen) return KeyLook::Selected;
    return available && reason == Reason::None ? KeyLook::Plain : KeyLook::Dim;
}

// The connectors belong to the radio, the switch does not need it
Reason why_no_connector(const RadioAccess &radio) {
    const Reason reason = why_no_change(radio);
    return reason == Reason::None && !radio.power ? Reason::RadioOff : reason;
}

}  // namespace

std::array<RowValue, 1> antennas_rows(const AntennasValues &values) {
    return {{{.value = values.use_switch,
              .note = !values.use_switch      ? "The switch itself is not turned off"
                      : values.switch_answers ? "Connected"
                                              : "No answer",
              .reason = why_no_change(values.radio),
              .alarm = values.use_switch && !values.switch_answers}}};
}

Message antennas_message(const AntennasValues &values) {
    const Reason reason = values.switch_chooses() ? why_no_change(values.radio) : why_no_connector(values.radio);
    const RowValue refused = {.reason = reason};
    if (reason != Reason::None) return message_for({&refused, 1});
    if (!values.use_switch) return {"The two connectors on the radio"};
    if (!values.switch_answers) return {"No answer from the antenna switch", MessageKind::Warning};
    const bool all = std::ranges::all_of(values.available, [](bool available) { return available; });
    return {all ? "" : "Dim antennas are not available now"};
}

void AntennasPage::create(lv_obj_t *screen, RowAction action) {
    action_ = action;
    create_part(screen, {kContentX, kHeaderHeight, kContentWidth, kHeight - kHeaderHeight});
    row_.create(obj(), kRowY, kRowHeight, kRow, static_cast<int>(AntennasRow::UseSwitch), action);
}

void AntennasPage::create_keys(bool of_switch) {
    changed_ = keys_ != nullptr;
    changed_at_ = lv_tick_get();
    keys_.reset();  // First, so that both kinds never need memory at the same time
    of_switch_ = of_switch;
    const int count = of_switch ? kSwitchAntennas : static_cast<int>(std::size(kConnectors));
    const float height = of_switch ? kSwitchKeyHeight : kConnectorHeight;
    keys_ = std::make_unique<AntennaKey[]>(count);
    for (int i = 0; i < count; i++) {
        AntennaKey &one = keys_[i];
        one.page = this;
        one.number = of_switch ? i + 1 : i;
        one.key.create(obj(), {kContentX + static_cast<float>(i % kColumns) * (kKeyWidth + kGap),
                               kHeaderHeight + static_cast<float>(i / kColumns) * (height + kGap), kKeyWidth, height});
        if (!of_switch) one.key.set_text(kConnectors[i]);
        one.key.set_action(Trigger::Press, {AntennaKey::on_press, &one});
    }
}

void AntennasPage::show(const AntennasValues &values) {
    if (const bool of_switch = values.switch_chooses(); keys_ == nullptr || of_switch_ != of_switch) create_keys(of_switch);
    row_.show(antennas_rows(values)[0]);
    if (of_switch_) {
        const Reason reason = why_no_change(values.radio);
        for (int i = 0; i < kSwitchAntennas; i++) {
            const bool available = values.available[i];
            keys_[i].chosen = values.switch_antenna == i + 1;
            keys_[i].key.set_text(values.names[i] != nullptr ? values.names[i] : "");
            keys_[i].key.set_look(look(keys_[i].chosen, available, reason), keys_[i].chosen || available);
        }
        return;
    }
    const Reason reason = why_no_connector(values.radio);
    for (int i = 0; i < static_cast<int>(std::size(kConnectors)); i++) {
        keys_[i].chosen = values.radio_antenna == i;
        keys_[i].key.set_look(look(keys_[i].chosen, true, reason));
    }
}

void AntennasPage::AntennaKey::on_press(void *context) {
    const AntennaKey &pressed = *static_cast<AntennaKey *>(context);
    if (pressed.chosen || pressed.page->ignores_touch()) return;
    const AntennasRow row = pressed.page->of_switch_ ? AntennasRow::SwitchAntenna : AntennasRow::RadioAntenna;
    pressed.page->action_(static_cast<int>(row), pressed.number);
}

bool AntennasPage::ignores_touch() const { return changed_ && lv_tick_elaps(changed_at_) < kIgnoreMs; }

void AntennasPage::draw(Painter &painter) const {
    painter.rect({kContentX, kLineY, kContentWidth, kLineHeight}, color::kLine);
}

}  // namespace ui

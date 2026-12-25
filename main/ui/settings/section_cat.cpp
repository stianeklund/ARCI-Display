#include "settings/section_cat.h"

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kAutoInformation[] = {"OFF", "AI2", "AI4"};
constexpr const char *kTransverter[] = {"OFF", "DISPLAY", "DISPLAY + PC"};
constexpr const char *kNoAnswerYet = "Not known yet";

// In the order of CatRow
constexpr RowSpec kRows[] = {
    {.label = "Radio link", .note = "Through ARCI", .type = RowType::Info},
    {.label = "Auto information (AI)", .options = kAutoInformation, .first_is_off = true},
    {.label = "CAT polling", .note = "Only needed if values stop updating", .options = kOffOn, .first_is_off = true},
    {.label = "Updates from ARCI", .options = kOffOn, .first_is_off = true},
    {.label = "Transverter frequency", .options = kTransverter, .first_is_off = true},
};

template <typename T>
int option(const std::optional<T> &value) { return value ? static_cast<int>(*value) : kNotKnown; }

const char *auto_information_note(const CatValues &values) {
    if (!values.auto_information) return kNoAnswerYet;
    switch (*values.auto_information) {
        case AutoInformation::Off: break;
        case AutoInformation::On: return "Changes arrive by themselves";
        case AutoInformation::OnWithBackup: return "As AI2, also after the radio has been off";
    }
    return values.polling ? "Only CAT polling updates the main screen" : "The main screen stands still without polling";
}

const char *arci_updates_note(const std::optional<bool> &on) {
    return !on ? kNoAnswerYet : *on ? "OFF freezes the main screen" : "The main screen shows old values";
}

const char *transverter_note(const std::optional<TransverterFrequency> &now) {
    if (!now) return kNoAnswerYet;
    switch (*now) {
        case TransverterFrequency::Off: break;
        case TransverterFrequency::AddedByDisplay: return "Offset added by this display";
        case TransverterFrequency::AddedByArci: return "By ARCI, needs XVTR on";
    }
    return "Shows the radio frequency";
}

}  // namespace

std::span<const RowSpec> cat_specs() { return kRows; }

std::array<RowValue, 5> cat_rows(const CatValues &values) {
    const RadioAccess &radio = values.radio;
    return {{
        {.text = !radio.power ? "Radio off" : radio.link ? "Connected" : "Link lost", .alarm = radio.power && !radio.link},
        {.value = option(values.auto_information), .note = auto_information_note(values)},
        {.value = values.polling},
        // Also while locked: with the updates off, nothing else tells that the lock is gone
        {.value = option(values.arci_updates),
         .note = arci_updates_note(values.arci_updates),
         .reason = radio.link ? Reason::None : Reason::LinkLost},
        {.value = option(values.transverter), .note = transverter_note(values.transverter), .reason = why_no_change(radio)},
    }};
}

}  // namespace ui

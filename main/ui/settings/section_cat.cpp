#include "settings/section_cat.h"

namespace ui {
namespace {

constexpr const char *kOffOn[] = {"OFF", "ON"};
constexpr const char *kAutoInformation[] = {"OFF", "AI2", "AI4"};
constexpr const char *kTransverter[] = {"OFF", "DISPLAY", "ARCI"};
constexpr const char *kRestart[] = {"RESTART"};
constexpr const char *kNoAnswerYet = "Not known yet";

// In the order of CatRow
constexpr RowSpec kRows[] = {
    {.label = "Radio link", .note = "Through ARCI", .type = RowType::Info},
    {.label = "AI mode", .options = kAutoInformation, .first_is_off = true},
    {.label = "CAT polling", .note = "Only needed if values stop updating", .options = kOffOn, .first_is_off = true},
    {.label = "ARCI updates", .options = kOffOn, .first_is_off = true},
    {.label = "Transverter offset", .options = kTransverter, .first_is_off = true},
    {.label = "Restart display", .note = "ARCI and the radio keep running", .type = RowType::Button, .options = kRestart},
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

const char *transverter_note(const std::optional<TransverterOffset> &now) {
    if (!now) return kNoAnswerYet;
    switch (*now) {
        case TransverterOffset::Off: break;
        case TransverterOffset::AddedByDisplay: return "Only on this display, not for the PC";
        case TransverterOffset::AddedByArci: return "The PC gets it too, needs XVTR on";
    }
    return "Shows the radio frequency";
}

}  // namespace

PageSpec cat_page() { return {kRows, {"CAT", "SYSTEM"}, static_cast<size_t>(CatRow::Transverter)}; }

std::array<RowValue, kCatRows> cat_rows(const CatValues &values) {
    const RadioAccess &radio = values.radio;
    return {{
        {.text = !radio.power ? "Radio off" : radio.link ? "Connected" : "No ARCI", .alarm = radio.power && !radio.link},
        // The radio's own command
        {.value = option(values.auto_information),
         .note = auto_information_note(values),
         .reason = radio.remote_lost ? Reason::RemoteLost : Reason::None},
        {.value = values.polling},
        // Also while locked: with the updates off, nothing else tells that the lock is gone
        {.value = option(values.arci_updates),
         .note = arci_updates_note(values.arci_updates),
         .reason = radio.link ? Reason::None : Reason::NoArci},
        {.value = option(values.transverter),
         .note = transverter_note(values.transverter),
         .reason = why_no_change(of_arci(radio))},
        // The display's own: neither the link nor the lock stops it
        {.reason = radio.transmitting ? Reason::OnAir : Reason::None},
    }};
}

}  // namespace ui

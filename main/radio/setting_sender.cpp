#include "setting_sender.h"

#include <algorithm>
#include <cstdio>

#include "antenna_choice.h"
#include "radio_menu.h"

namespace radio {
namespace {

// A command is the start, a number with its digits, and the end. The number is the position in the range, or the value
// itself. The question is only the start with ';'
struct Command {
    const char *start;
    RadioMenu range;
    int digits = 1;
    int first_number = 0;  // The number of the first position
    const char *end = ";";
    bool sends_value = false;
    bool keeps_working_when_locked = false;
    bool only_on_receive = false;
    bool needs_radio = true;
};

constexpr RadioMenu kSwitch{0, 0, 1};
constexpr RadioMenu kKeyingSpeed{0, 4, 60};

// In the order of RadioSetting
constexpr Command kCommands[] = {
    {.start = "EX0060000", .range = kSidetoneMenu, .digits = 2},
    {.start = "EX0400000", .range = kCwPitchMenu, .digits = 2},
    {.start = "EX0530000", .range = kFmMicGainMenu},
    {.start = "EX0710000", .range = kUsbInputMenu},
    {.start = "EX0720000", .range = kUsbOutputMenu},
    {.start = "EX0730000", .range = kAcc2InputMenu},
    {.start = "EX0740000", .range = kAcc2OutputMenu},
    {.start = "UIFF", .range = kSwitch, .needs_radio = false},
    {.start = "UIXD", .range = kSwitch, .only_on_receive = true, .needs_radio = false},
    // Also while locked: with the updates off, nothing else tells that the lock is gone
    {.start = "UIDE", .range = kSwitch, .keeps_working_when_locked = true, .needs_radio = false},
    // 9: leave the receive antenna and the drive output
    {.start = "AN", .range = kSwitch, .first_number = kFirstConnectorNumber, .end = "99;", .only_on_receive = true},
    {.start = "KS", .range = kKeyingSpeed, .digits = 3, .sends_value = true},
};
static_assert(std::size(kCommands) == kRadioSettingCount);

const Command &command_of(RadioSetting setting) { return kCommands[static_cast<size_t>(setting)]; }

// A message for it can get there. What needs the radio goes through the call to the radio unit
bool reachable(const Command &command, const RadioAvailability &now) {
    return now.link && !(now.remote_lost && command.needs_radio);
}

}  // namespace

Refusal refusal(RadioSetting setting, const RadioAvailability &now) {
    const Command &command = command_of(setting);
    if (now.locked && !command.keeps_working_when_locked) return Refusal::Locked;
    if (now.remote_lost && command.needs_radio) return Refusal::RemoteLost;
    if (!now.link) return Refusal::NoArci;
    if (now.transmitting && command.only_on_receive) return Refusal::OnAir;
    if (!now.transmit_known && command.only_on_receive) return Refusal::TransmitUnknown;
    if (!now.power && command.needs_radio) return Refusal::RadioOff;
    return Refusal::None;
}

Refusal SettingSender::change(RadioSetting setting, int value, const RadioAvailability &now) {
    if (const Refusal refused = refusal(setting, now); refused != Refusal::None) return refused;

    const RadioMenu &range = command_of(setting).range;
    value = range.value_at(range.position_of(value));
    Entry &entry = entries_[static_cast<size_t>(setting)];
    if (entry.step != Step::Done && entry.wanted == value) return Refusal::None;
    entry.wanted = value;
    entry.step = entry.sent == value ? Step::Ask : Step::Send;
    return Refusal::None;
}

// A value that did not leave. True when the value to show changed
bool SettingSender::stop(Entry &entry) {
    if (entry.step != Step::Send) return false;
    entry.step = entry.sent ? Step::Ask : Step::Done;
    if (entry.sent) entry.wanted = *entry.sent;
    return true;
}

bool SettingSender::due(const Entry &entry, RadioSetting setting, uint32_t now_ms, const RadioAvailability &now) {
    if (!reachable(command_of(setting), now)) return false;
    if (entry.step == Step::Send) return true;
    return entry.step == Step::Ask && now_ms - entry.since_ms >= kAskAfterMs &&
           (now.updates || setting == RadioSetting::UpdatesFromArci);
}

bool SettingSender::tick(uint32_t now_ms, const RadioAvailability &now, Send send) {
    bool ended = false;
    for (size_t i = 0; i < entries_.size(); ++i) {
        Entry &entry = entries_[i];
        if (refusal(static_cast<RadioSetting>(i), now) != Refusal::None) ended |= stop(entry);
        if (entry.step != Step::WaitForAnswer) continue;
        if (!reachable(command_of(static_cast<RadioSetting>(i)), now)) {
            entry.step = Step::Ask;  // The answer can be lost on the way
        } else if (now_ms - entry.since_ms >= kAnswerMs) {
            entry = {};
            ended = true;
        }
    }
    if (!now.link || (last_message_ms_ && now_ms - *last_message_ms_ < kIntervalMs)) return ended;

    for (size_t i = 0; i < entries_.size(); ++i) {
        const size_t index = (next_ + i) % entries_.size();
        const RadioSetting setting = static_cast<RadioSetting>(index);
        Entry &entry = entries_[index];
        if (!due(entry, setting, now_ms, now)) continue;

        const Command &command = command_of(setting);
        const bool question = entry.step == Step::Ask;
        char message[16];
        const int number = command.sends_value ? entry.wanted : command.first_number + command.range.position_of(entry.wanted);
        if (question) std::snprintf(message, sizeof message, "%s;", command.start);
        else std::snprintf(message, sizeof message, "%s%0*d%s", command.start, command.digits, number, command.end);
        if (!send(message)) break;

        if (!question) entry.sent = entry.wanted;
        entry.step = question ? Step::WaitForAnswer : Step::Ask;
        entry.since_ms = now_ms;
        last_message_ms_ = now_ms;
        next_ = index + 1;
        break;
    }
    return ended;
}

std::optional<int> SettingSender::wanted(RadioSetting setting) const {
    const Entry &entry = entries_[static_cast<size_t>(setting)];
    return entry.step == Step::Done ? std::nullopt : std::optional(entry.wanted);
}

bool SettingSender::idle() const {
    return std::ranges::all_of(entries_, [](const Entry &entry) { return entry.step == Step::Done; });
}

}  // namespace radio

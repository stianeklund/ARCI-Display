// Sends changes of the settings that are kept in the radio or in ARCI, and asks each one back afterwards. While a key
// or a slider is held only the newest value goes out, and the last one always does.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace radio {

enum class RadioSetting : uint8_t {
    Sidetone,  // This and the next six as the menu of the radio shows them, see radio_menu.h
    CwPitch,   // Hz
    FmMicGain,
    UsbInput,
    UsbOutput,
    Acc2Input,
    Acc2Output,
    FilterFollowsVfo,    // UIFF. The display keeps it, see filter_choice_keeper.h
    TransverterByArci,   // UIXD
    UpdatesFromArci,     // UIDE
    AntennaConnector,    // AN: 0 is ANT 1, 1 is ANT 2
    KeyingSpeed,         // KS, WPM
    Count,
};
inline constexpr size_t kRadioSettingCount = static_cast<size_t>(RadioSetting::Count);

struct RadioAvailability {
    bool link = false;  // ARCI is heard
    bool power = false;
    bool transmitting = false;
    bool transmit_known = true;  // False: it could be transmitting now
    bool locked = false;
    bool updates = true;  // False: ARCI only answers UIDE;
    bool remote_lost = false;  // The call to the radio unit is down: nothing can be for the radio then
};

enum class Refusal : uint8_t { None, Locked, NoArci, RemoteLost, OnAir, TransmitUnknown, RadioOff };

Refusal refusal(RadioSetting setting, const RadioAvailability &now);

class SettingSender {
public:
    // False when there is no place for the message now. It is then offered again
    using Send = bool (*)(const char *message);

    static constexpr uint32_t kIntervalMs = 100;   // Between two messages
    static constexpr uint32_t kAskAfterMs = 300;   // Longer than the time between two steps of a held key
    static constexpr uint32_t kAnswerMs = 1000;

    // Takes a new value, unless it is refused
    Refusal change(RadioSetting setting, int value, const RadioAvailability &now);

    // Often, for example every 20 ms, until idle(). True when a value of wanted() ended
    bool tick(uint32_t now_ms, const RadioAvailability &now, Send send);

    // The value to show instead of the one the radio told last. It ends some time after the question,
    // so a value that ARCI did not accept goes back to the old one
    std::optional<int> wanted(RadioSetting setting) const;

    bool idle() const;

private:
    enum class Step : uint8_t { Done, Send, Ask, WaitForAnswer };

    struct Entry {
        Step step = Step::Done;
        int wanted = 0;
        std::optional<int> sent;  // Not asked back yet
        uint32_t since_ms = 0;    // The last message
    };

    static bool due(const Entry &entry, RadioSetting setting, uint32_t now_ms, const RadioAvailability &now);
    static bool stop(Entry &entry);

    std::array<Entry, kRadioSettingCount> entries_;
    size_t next_ = 0;  // Each setting gets its turn
    std::optional<uint32_t> last_message_ms_;
};

}  // namespace radio

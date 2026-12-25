// The filter while a finger changes it. The finger sets what is shown; the radio gets the newest value at most ten times
// per second and always the last one. Afterwards it is asked, and the answer is shown again. ARCI often gives that answer
// itself, with the value it was sent last.
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "filter_scale.h"

namespace radio {

class FilterEditor {
public:
    // False when there is no place for the message now. It is then offered again
    using Send = bool (*)(const char *message);

    static constexpr uint32_t kIntervalMs = 100;  // Between two messages
    static constexpr uint32_t kAskAfterMs = 300;  // Longer than the time between two steps of a held key
    static constexpr uint32_t kAnswerMs = 1000;

    // For a finger: how far it goes for one step of a table, however near or far apart the two are on the ruler. Below the
    // least one a step could not be stopped at, above the most the last ones could lie behind the edge of the screen
    static constexpr float kLeastTravel = 12, kMostTravel = 42;
    static constexpr float kFirmly = 3;  // Past the middle between two steps, so that a shaking finger stays on one

    // What the radio told, whenever it changes. Another mode, DATA or the other filter ends every change, and the finger
    // must take a handle again. A notch that was sent is still asked
    void set_radio(const FilterReadings &readings);

    // Both only when the change is allowed now
    void hold(FilterControl control);  // A finger takes it. Nothing changes yet
    void step_notch(int steps);

    // distance: of the finger from where it took the control, more than 0 for a higher value. per_hz: the distance of 1 Hz
    // of the value on the ruler. Does nothing unless a control is held
    void pull(float distance, float per_hz);
    void release();

    // Often, for example every 20 ms, until idle()
    void tick(uint32_t now_ms, Send send);

    // Locked, link lost or radio off: what was not sent yet is forgotten. Without a link, tick() must wait too
    void cancel();

    bool idle() const;
    const FilterReadings &shown() const { return shown_; }  // The radio's values with the changes on top

    // They stand still under a finger as long as everything fits
    const FilterRuler &ruler() const { return ruler_; }
    const FilterRuler &ruler_with_notch() const { return notch_ruler_; }

private:
    enum class Step : uint8_t { Done, Send, Ask, WaitForAnswer };

    struct Change {
        Step step = Step::Done;
        FilterCommand command = FilterCommand::BP;
        int wanted = 0;
        std::optional<int> sent;
        int before = 0;         // What the radio had told when it was asked
        uint32_t since_ms = 0;  // The last message

        void forget_unsent();
    };

    void change(FilterControl control, int value);
    bool is_held(const Change &change) const;
    void update();

    FilterReadings radio_, shown_;
    FilterRuler ruler_, notch_ruler_;
    std::array<Change, kFilterControls> changes_;
    std::optional<FilterControl> held_;
    float pulled_ = 0;    // The last distance
    float value_at_ = 0;  // The distance at which the shown value stands
    float per_hz_ = 0;
    std::optional<uint32_t> last_message_ms_;
};

}  // namespace radio

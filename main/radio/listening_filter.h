// The listening filter. The radio's own filter stands wide, so that the waterfall shows much, and the operator hears a
// part of it through a filter in the sound of the display. This keeps its edges, for each mode group and filter A and B,
// and says what the radio and the display's filter are to be set to. No LVGL, no ESP-IDF.
//
// A place is a mode group and A or B. The radio is opened at a place when the listening filter is switched on there, and
// when the place is entered while it is on. Nothing else makes it set anything, so a filter that the operator sets
// elsewhere stands until then, and there is no loop.
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "filter_scale.h"

namespace radio {

// Kept over a restart. All zero: off, and nothing known
struct ListeningState {
    static constexpr int kPlaces = 10;  // SSB, SSB-DATA, CW, FSK and AM, each with filter A and B
    // How the radio was opened at a place, so that what it has then is known again. These are stored: the numbers stay
    enum : uint8_t { kNotOpened, kWidest, kForVoice, kForWideView };
    struct Place {
        int16_t low_hz = 0, high_hz = 0;  // As wanted, so they can reach past what is heard, below 0 too. High 0: none yet
        uint8_t opened = kNotOpened;      // Else the radio has not got these back
        uint8_t unused = 0;
        bool operator==(const Place &) const = default;
    };
    std::array<Place, kPlaces> places = {};
    uint8_t on = 0;
    uint8_t last = 0;  // The place listened at last, for the time after a start
    bool operator==(const ListeningState &) const = default;
};

// Of the filter in the sound of the display
struct ListeningEdges {
    uint16_t low_hz = 0, high_hz = 0;
    bool operator==(const ListeningEdges &) const = default;
};

class ListeningFilter {
public:
    using Send = bool (*)(const char *message);                  // As FilterEditor::Send
    using Hear = void (*)(std::optional<ListeningEdges> edges);  // The filter of the display. Empty: none

    static constexpr uint16_t kLowestHz = 50, kHighestHz = 5000, kNarrowestHz = 50;  // What the sound filter takes
    static constexpr int kBetweenCuts = 200;
    // In SSB and SSB-DATA the radio is opened to here, unless the filter was wider before. See Radio::wide_view
    static constexpr int kVoiceEndHz = 3400;

    static constexpr uint32_t kIntervalMs = 100;    // Between two messages
    static constexpr uint32_t kSettleMs = 1000;     // The values of a new mode or filter come one after another
    static constexpr uint32_t kAnswerWaitMs = 300;  // After the questions, before the values count
    static constexpr uint32_t kAskAfterMs = 300;    // After the last value that was set
    static constexpr uint32_t kConfirmMs = 1000;    // The radio has this long to say that it has the values

    // What is known of the radio
    struct Radio {
        FilterReadings readings;
        bool heard = false;       // ARCI and the radio. Not so: nothing said of them holds
        bool call = false;        // Only then the sound of the radio goes through the display
        bool may_change = false;  // Not locked and not transmitting
        bool answered = false;    // All that was asked is answered, and no finger changes the radio's filter
        bool wide_view = true;    // Set: in SSB, without DATA, the radio is opened to 5000 Hz, for the waterfall
    };

    ListeningFilter(Send send, Hear hear) : send_(send), hear_(hear) {}

    void restore(const ListeningState &state);
    const ListeningState &state() const { return state_; }

    // At every change of the radio, and often while working()
    void tick(uint32_t now_ms, const Radio &radio);

    bool on() const { return state_.on != 0; }
    bool offered() const;  // The call is up and the mode has a listening filter
    bool toggle();         // False: not now
    // Something waits for time to pass, and values of the radio change by this
    bool working() const { return phase_ != Phase::Rest; }

    // What the speaker has now
    const std::optional<ListeningEdges> &heard() const { return heard_; }
    std::optional<FilterView> view() const;  // The same as a filter of the radio's kind, for the pictures
    const FilterRuler &ruler() const { return ruler_; }

    // Changes of the listening filter. Nothing happens unless it is on, in force here and may be changed
    void turn_width(int clicks);             // With cuts the low cut
    void turn_shift(int clicks, int speed);  // With cuts the high cut, else the center
    void reset();                            // The usual filter of the mode

    // As FilterEditor, but the value follows the finger
    void hold(FilterControl control);
    void pull(float distance, float per_hz);
    void release() { held_.reset(); }

private:
    enum class Phase : uint8_t { Rest, Ask, Wait, Set, Confirm };

    // What makes a visit: the place, its kind of filter and whether it is listened to
    struct Key {
        int place = -1;  // -1: the mode has none
        FilterKind kind = FilterKind::Unknown;
        bool listens = false;
        bool wide = false;  // Opened for the wide view, which is a setting
        bool operator==(const Key &) const = default;
    };

    struct Order {
        FilterCommand command;
        int value;
    };

    std::optional<Key> key_now() const;  // Empty: the place is not known
    void visit(const Key &key);
    void work(uint32_t now_ms);
    void act();
    void finish(uint32_t now_ms);
    bool send(const char *message, uint32_t now_ms);
    void order(int low_hz, int high_hz);  // For the kind of the place visited
    uint8_t opening() const;              // How the radio is to be opened, or was
    void order_open(uint8_t how);         // As wide as that way of opening is
    void keep_opened_orders();
    bool complete() const;
    std::optional<ListeningEdges> wanted() const;
    void update();

    ListeningState::Place *editable();
    void set_edges(int low_hz, int high_hz);
    void set_low(int hz);
    void set_high(int hz);
    void set_around(int center_hz, int width_hz);
    void shift_to(int center_hz);
    int value_of_held(const ListeningState::Place &place) const;

    Send send_;
    Hear hear_;
    ListeningState state_;
    Radio radio_;
    FilterReadings seen_;  // Without the notch
    std::optional<Key> visited_;
    Phase phase_ = Phase::Rest;
    bool capture_ = false;      // Switched on: the radio's present filter is the one to listen with
    bool giving_back_ = false;  // Of the orders
    bool reopen_ = false;       // Only the setting of the view has changed at this visit
    std::array<Order, 2> orders_ = {};
    int count_ = 0, next_ = 0;  // Of the orders, or of the questions
    uint32_t changed_ms_ = 0, since_ms_ = 0;
    std::optional<uint32_t> sent_ms_;

    std::optional<ListeningEdges> heard_;
    FilterRuler ruler_;

    std::optional<FilterControl> held_;
    float base_value_ = 0, base_distance_ = 0, distance_ = 0, per_hz_ = 0;
    int held_center_ = 0;
};

}  // namespace radio

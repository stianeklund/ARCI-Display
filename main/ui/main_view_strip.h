// The strip that is open on the main screen: which one, what it offers, and what a touch in it means for the radio.
#pragma once

#include <optional>

#include "main_screen/sound_strip.h"
#include "main_screen/strip.h"
#include "radio/adjust_state.h"
#include "radio/frequency_entry.h"
#include "radio/pick.h"

class MainViewStrip {
public:
    std::optional<radio::Touch> key() const { return key_; }  // The key it belongs to. Empty: closed
    void open(radio::Touch key, const radio::ChoiceState &state);
    void close() {
        key_.reset();
        marked_.reset();
        drawn_ = {};
    }

    // The level that ARCI's knob turns belongs to this strip
    bool has_level(radio::Control control) const;
    // In every update. The strip has to close when it is no longer offered
    bool still_offered(const radio::ChoiceState &state) const;
    void note_frequency(const radio::VfoState &vfo);
    // In every update. True once after its keys began to do something else: the tuner started or stopped, so TUNE means
    // the other thing, or an F-key got another macro,
    // or may be used now that ARCI has told its macro, or the antennas are now those of the server or of the radio
    bool take_new_meaning(const radio::ChoiceState &state);

    radio::Pick pick(int option, radio::ChoiceState state);

    // The SHIFT/WIDTH knob of ARCI. It has no place in the strip before its first click, which counts from the chosen
    // option, and after a touch
    bool takes_knob() const { return key_ && key_ != radio::Touch::Filter; }  // There it is the filter itself
    bool chooses_by_turning() const;  // The others need a push: they transmit, or change the band, the mode or more
    void turn(int clicks, const radio::ChoiceState &state);
    std::optional<int> marked() const { return marked_; }
    void forget_mark() { marked_.reset(); }

    ui::StripData data(const radio::ChoiceState &state) const;
    ui::SoundStripData sound_data() const;  // Closed unless it is the strip WATERFALL
    const char *typed() const { return key_ == radio::Touch::Frequency ? entry_.text() : nullptr; }

private:
    // What decides what its keys do, apart from what they show
    struct Meaning {
        bool tuning = false;
        radio::FKeys f_keys = {};
        bool antenna_server = false;

        bool operator==(const Meaning &) const = default;
    };
    Meaning meaning_in(const radio::ChoiceState &state) const;
    radio::Pick pick_tuner(int option, const radio::ChoiceState &state) const;
    radio::Pick press_key(int option, const radio::ChoiceState &state);
    radio::Pick press_sound_key(int option, const radio::ChoiceState &state);

    std::optional<radio::Touch> key_;
    std::optional<int> marked_;  // An option, or the extra one
    Meaning drawn_;
    radio::FrequencyEntry entry_;
    uint32_t last_60m_hz_ = 0;  // The radio has no command to go back there
};

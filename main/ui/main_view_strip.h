// The strip that is open on the main screen: which one, what it offers, and what a touch in it means for the radio.
#pragma once

#include <optional>

#include "main_screen/strip.h"
#include "radio/adjust_state.h"
#include "radio/frequency_entry.h"
#include "radio/pick.h"

class MainViewStrip {
public:
    std::optional<radio::Touch> key() const { return key_; }  // The key it belongs to. Empty: closed
    void open(radio::Touch key, const radio::ChoiceState &state);
    void close() { key_.reset(); }

    // The level that ARCI's knob turns belongs to this strip
    bool has_level(radio::Control control) const;
    // In every update. The strip has to close when it is no longer offered
    bool still_offered(const radio::ChoiceState &state) const;
    void note_frequency(const radio::VfoState &vfo);
    // True once after the tuner started or stopped: TUNE then means the other thing
    bool take_new_meaning(const radio::ChoiceState &state);

    radio::Pick pick(int option, radio::ChoiceState state);

    ui::StripData data(const radio::ChoiceState &state) const;
    const char *typed() const { return key_ == radio::Touch::Frequency ? entry_.text() : nullptr; }

private:
    radio::Pick pick_tuner(int option, const radio::ChoiceState &state) const;
    radio::Pick press_key(int option, const radio::ChoiceState &state);

    std::optional<radio::Touch> key_;
    bool while_tuning_ = false;
    radio::FrequencyEntry entry_;
    uint32_t last_60m_hz_ = 0;  // The radio has no command to go back there
};

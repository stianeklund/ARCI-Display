// The other side of the UI: a radio with ARCI, the antenna switch, the flash and the parts of the board.
// It answers as they do, through the real subjects, a moment after the question.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "antenna_control.h"
#include "cat_polling.h"
#include "cat_shared_types.h"
#include "radio/adjust_state.h"
#include "radio/macro_store.h"
#include "radio/radio_event.h"
#include "radio/settings_knob.h"
#include "settings_storage.h"

struct MadeUpDevice {
    // Radio and ARCI
    bool link = true;
    bool power = true;
    bool updates = true;                // UIDE
    bool queue_full = false;            // Nothing can be sent
    std::map<int, int> menus = {{6, 5}, {40, 8}, {53, 1}, {71, 5}, {72, 4}, {73, 3}, {74, 2}};  // As positions
    int filter_follows = 0, offset_by_arci = 0, connector = 0;
    int keyer_wpm = 20;                 // KS
    radio::MacroStore macros;
    uint32_t macro_answer_ms = 0;       // What is asked now is answered later, as it was then
    std::string macro_answers_lost;     // The beginning of these, or empty: none
    std::string sent;                   // All commands and questions, except those of the link check
    std::vector<std::string> waiting;   // Not answered yet
    radio::ConsoleMessage console;      // A knob turned at the console, told once
    std::vector<radio::KnobEvent> knob;  // The SHIFT/WIDTH knob in the settings, the oldest first
    bool settings_told_open = false;    // UISN, as ARCI last heard it. Not in sent
    int settings_told = 0;              // How often
    bool arci_started = false;          // ARCI asked UIPT;, told once

    // Board
    uint8_t backlight = 0, last_backlight = 0;  // The last one is not 0
    int restarts = 0;
    int frequency_questions = 0;

    // Display side of the CAT link
    cat_ai_mode_t ai_mode = AI_MODE_UNKNOWN;
    bool ai_can_be_sent = true;
    bool polling = false;
    bool offset_by_display = false;

    // Flash
    user_settings_t saved = {};
    int saves = 0;
    bool save_pending = false;

    // Antenna switch
    bool switch_used = false;
    bool switch_answers = true;
    int switch_wanted = 0;
    bool switching_allowed = false;  // As the screen last said

    void answer();
    void set_macro(int id, int place, const char *name, const char *command);
    void event(radio::RadioEvent::Kind kind, int value = 0);
    void switch_state(int active);
};

extern MadeUpDevice device;

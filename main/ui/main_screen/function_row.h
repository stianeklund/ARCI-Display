// The nine function words at the bottom of the top panel. They have no background: the panel behind them, and the line
// above, belong to the top panel, which must be created first.
#pragma once

#include <array>

#include "main_screen/function_word.h"
#include "main_screen/layout.h"
#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"

namespace ui {

struct FunctionWordValues {
    LampState state = LampState::Off;
    const char *text = nullptr;  // Only when it is not the usual word: BK-IN, CARR, A.NOTCH, NR1 and so on
};

struct FunctionRowValues {
    std::array<FunctionWordValues, main_layout::kColumns> words;  // In the order of FunctionKey
    RadioState radio = RadioState::Off;  // Off: nothing is shown
    FunctionTouch touch = FunctionTouch::TouchKeys;
    bool strip_open = false;  // The words are only lamps while something is being chosen

    FunctionWordValues &operator[](FunctionKey key) { return words[static_cast<size_t>(key)]; }
};

class FunctionRow : public Part {
public:
    void create(lv_obj_t *screen, Callback<FunctionKey> on_press);

    // Texts are copied
    void show(const FunctionRowValues &values);

private:
    void draw(Painter &) const override {}

    std::array<FunctionWord, main_layout::kColumns> words_;
};

}  // namespace ui

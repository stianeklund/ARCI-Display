// The names of F1 to F6 along the lower edge, each above its key on the console: of the key pressed, and below it of the
// key held. They cannot be touched.
#pragma once

#include <array>

#include "main_screen/main_screen_choices.h"
#include "main_screen/radio_state.h"
#include "widgets/part.h"

namespace ui {

struct KeyNamesValues {
    static constexpr int kKeys = 6;
    // Null or empty when the key has no macro. Copied, and cut to fit
    std::array<const char *, kKeys> pressed = {};
    std::array<const char *, kKeys> held = {};
    RadioState radio = RadioState::Off;  // Off: only the panel is left
};

class KeyNames : public Part {
public:
    void create(lv_obj_t *parent, KeyNamesShown shown);
    void show(const KeyNamesValues &values);

private:
    struct Name {
        char text[64] = "";
        float x = 0;
        Letters letters = {TextSize::k18, Weight::Wide};
        bool dim = false;
        bool operator==(const Name &other) const;
    };

    void show_pressed(int key, const char *name);
    void show_held(int key, const char *name);
    void draw(Painter &painter) const override;

    bool two_lines_ = false;
    std::array<Name, KeyNamesValues::kKeys> pressed_, held_;
    bool link_lost_ = false;
    bool radio_off_ = true;
};

}  // namespace ui

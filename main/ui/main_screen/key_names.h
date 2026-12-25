// The names of F1 to F6 along the lower edge, each above its key on the console. They cannot be touched.
#pragma once

#include <array>

#include "main_screen/radio_state.h"
#include "widgets/part.h"

namespace ui {

struct KeyNamesValues {
    std::array<const char *, 6> names = {};  // Null or empty when the key has no macro. Copied, and cut to fit
    RadioState radio = RadioState::Off;  // Off: only the panel is left
};

class KeyNames : public Part {
public:
    void create(lv_obj_t *screen);
    void show(const KeyNamesValues &values);

private:
    struct Name {
        char text[64] = "";
        float x = 0;
        bool dim = false;
    };

    void draw(Painter &painter) const override;

    std::array<Name, 6> names_;
    bool link_lost_ = false;
    bool radio_off_ = true;
};

}  // namespace ui

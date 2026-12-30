// One option of a strip: a key with a label and sometimes a note.
#pragma once

#include "widgets/part.h"

namespace ui {

struct StripOption {
    const char *label = nullptr;  // Null: there is no such option
    const char *note = "";        // Small, below the label
    bool chosen = false;
    bool transmits = false;       // Red frame, apart from the others, and it answers when the finger is lifted
    bool available = true;        // False: gray. It still answers, so that the caller can say why
    bool wide = false;            // Takes two columns
    bool marked = false;          // The SHIFT/WIDTH knob of ARCI is here: a bar at the left
    const char *f_key = "";       // F1 to F6, in front of the name of its macro. It answers when the finger is lifted
};

class StripCell : public Part {
public:
    struct Place {
        Rect key;
        Rect touch;
        TextSize size;  // Of the label, except for the name of a macro
    };

    void create(lv_obj_t *strip, int number, Callback<int> on_touch);
    // Texts are copied, and cut when they are too long
    void show(const StripOption &option, const Place &place);

private:
    void draw(Painter &painter) const override;

    Callback<int> on_touch_;
    int number_ = 0;
    Place place_ = {{}, {}, TextSize::k26};
    char label_[32] = "";
    Letters letters_ = {TextSize::k26, Weight::Wide};  // Of the label
    char note_[16] = "";
    char f_key_[8] = "";
    bool chosen_ = false;
    bool transmits_ = false;
    bool available_ = true;
    bool marked_ = false;
};

}  // namespace ui

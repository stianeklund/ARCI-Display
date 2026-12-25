// One option of a strip: a key with a label and sometimes a note.
#pragma once

#include "widgets/part.h"

namespace ui {

struct StripOption {
    const char *label = nullptr;  // Null: there is no such option
    const char *note = "";        // Small, below the label
    bool chosen = false;
    bool transmits = false;       // Red frame, apart from the others, and it answers when the finger is lifted
};

class StripCell : public Part {
public:
    void create(lv_obj_t *strip, int number, Callback<int> on_touch);
    void show(const StripOption &option, const Rect &key, TextSize size);  // Texts are copied

private:
    void draw(Painter &painter) const override;

    Callback<int> on_touch_;
    int number_ = 0;
    Rect key_ = {};
    TextSize size_ = TextSize::k26;
    char label_[16] = "";
    char note_[16] = "";
    bool chosen_ = false;
    bool transmits_ = false;
};

}  // namespace ui

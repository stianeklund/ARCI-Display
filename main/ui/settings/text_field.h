// A box with a small label and a text that can be edited: it shows where the next letter goes, and a tap moves that.
#pragma once

#include <array>

#include "widgets/part.h"

namespace ui {

// The box itself: also used for a value that is not typed
void draw_field_box(Painter &painter, const Rect &box, const char *label, bool focused);

struct TextFieldValue {
    const char *text = "";     // Copied
    int caret = -1;            // Bytes before it, or -1 when the field is not in use
    bool transmits = false;    // Says so beside the label
    const char *note = "";     // At the right. Copied
};

class TextField final : public Part {
public:
    static constexpr float kHeight = 60, kReach = 4;  // Touched above and below the box

    // The action gets the place in the text that was touched
    void create(lv_obj_t *parent, const Rect &box, const char *label, Callback<int> action);
    void show(const TextFieldValue &value);

private:
    // What is visible of a text that is too long
    struct Window {
        int first = 0, end = 0;
        TextSize size = TextSize::k28;
        bool operator==(const Window &) const = default;
    };

    void draw(Painter &painter) const override;
    static void on_touch(lv_event_t *event);
    Window window_for(int caret) const;
    float x_of(int index) const;  // Where the letter at this place in the text starts
    int index_at(float x) const;

    Rect box_ = {};
    const char *label_ = "";
    Callback<int> action_;
    char text_[68] = {};
    char note_[32] = {};
    int caret_ = -1;
    bool transmits_ = false;
    Window window_;
};

}  // namespace ui

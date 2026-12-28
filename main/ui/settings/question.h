// The question before something is lost.
#pragma once

#include <memory>

#include "settings/cover_page.h"
#include "settings/knob_mark.h"
#include "settings/text_lines.h"
#include "widgets/touch_pause.h"

namespace ui {

class Question final : public CoverPage {
public:
    struct Texts {
        const char *title;
        const char *note = "";
        const char *yes;  // The red key
    };
    void create(lv_obj_t *screen, const Texts &texts, Action yes, Action cancel);

    // The knob. It starts at CANCEL, and does nothing else before that is marked. push() may delete the question
    void turn(int clicks);
    void push();
    void cancel();

private:
    void mark(bool yes);
    void say_yes();

    // The words, as a part of its own above the cover
    class Words final : public Part {
    public:
        void create(lv_obj_t *parent, const Texts &texts);

    private:
        void draw(Painter &painter) const override;
        TextLines title_;
        char note_[48] = {};
    };

    Words words_;
    Key cancel_, yes_;
    Action yes_action_, cancel_action_;
    std::unique_ptr<KnobMark> mark_;  // Only exists when the knob is used
    bool yes_marked_ = false;
    TouchPause pause_;  // The red key does not answer to the second touch of a double tap
};

}  // namespace ui

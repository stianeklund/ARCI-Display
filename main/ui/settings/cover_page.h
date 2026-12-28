// A page over the whole screen, on top of the settings: a black background that keeps touches away from what is
// below it, and a line at the top with the state of the radio and a title, or a message in its place.
#pragma once

#include "settings/settings_frame.h"
#include "widgets/key.h"

namespace ui {

class CoverPage : public Part {
public:
    void show_mark(StateMark mark) { head_.show(mark); }
    void show_message(const char *message) { head_.show_message(message); }  // Empty: the title again

protected:
    // right: where the space for the title ends
    void create_cover(lv_obj_t *screen, const char *title, float right);
    // A key in the line at the top, at the right of the title
    void create_head_key(Key &key, float x, float width, const char *text, Action action);

private:
    class Head final : public Part {
    public:
        void create(lv_obj_t *parent, const char *title, float right);
        void show(StateMark mark);
        void show_message(const char *message);

    private:
        void draw(Painter &painter) const override;

        StateMark mark_ = StateMark::None;
        char title_[32] = {}, message_[32] = {};
        float right_ = 0;
    };

    void draw(Painter &) const override {}

    Head head_;
};

}  // namespace ui

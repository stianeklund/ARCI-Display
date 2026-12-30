// A key: a filled rectangle with a short text or a sign. The touch area may be larger than what is seen.
#pragma once

#include <memory>

#include "widgets/part.h"

namespace ui {

enum class KeyLook : uint8_t {
    Plain,
    Selected,
    SelectedOff,  // The chosen option means "off"
    Danger,
    Alarm,        // Red: what was asked happens at once
    Waiting,      // Works, but something else must be done first
    Refused,      // Cannot be changed right now
    Dim,
};

enum class KeySign : uint8_t { Minus, Plus, Left, Right };

class Key final : public Part {
public:
    static constexpr float kTextMargin = 9;  // Both sides together

    ~Key() override;

    void create(lv_obj_t *parent, const Rect &key, const Rect &touch);
    void create(lv_obj_t *parent, const Rect &key) { create(parent, key, key); }

    // In the wide letters. A text that is too wide gets smaller, then two lines on a high key, and is cut last
    void set_text(const char *text, TextSize largest = TextSize::k20);
    void set_sign(KeySign sign);
    void set_marked(bool marked);  // The SHIFT/WIDTH knob of ARCI is here: a bar at the left, as on an option of a strip

    // Only a key that means nothing right now ignores touch. Refused and dim keys normally still answer
    void set_look(KeyLook look, bool touchable = true);

    void set_action(Trigger trigger, Action action);

    // Runs at once, after 450 ms and then every 90 ms while held, also when the finger slides off
    void set_repeating_action(Action action);

private:
    enum class Content : uint8_t { Text, Minus, Plus, Arrow };

    struct Label {
        char text[48] = {};  // The second line follows the end of the first
        uint8_t second = 0;  // Where it starts, or 0
        TextSize size = TextSize::k20;
        bool operator==(const Label &) const = default;
    };

    void draw(Painter &painter) const override;
    static void on_hold_start(void *key);
    static void on_hold_timer(lv_timer_t *timer);
    void stop_repeating();

    Rect key_ = {};
    Label label_;
    Content content_ = Content::Text;
    KeyLook look_ = KeyLook::Plain;
    bool touchable_ = true;
    bool marked_ = false;
    std::unique_ptr<ShapeMask> arrow_;  // Few keys have one
    Action repeated_;
    lv_timer_t *hold_timer_ = nullptr;  // Exists only around a hold
};

}  // namespace ui

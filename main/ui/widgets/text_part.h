// One line of text at a fixed place. New text redraws only from the first character that changed.
#pragma once

#include <array>

#include "widgets/part.h"

namespace ui {

class TextPart final : public Part {
public:
    // y is the center of the capitals. max_width is the room the text has beside x
    void create(lv_obj_t *parent, float x, float y, float max_width, const TextStyle &style, const char *text = "");
    void set(const char *text);
    void move_to(float y);
    void move_across(float x);

private:
    void draw(Painter &painter) const override;
    float left_edge(float width) const;
    Rect area() const;

    std::array<char, 24> text_ = {};
    float x_ = 0, y_ = 0, max_width_ = 0, width_ = 0;
    TextStyle style_;
};

}  // namespace ui

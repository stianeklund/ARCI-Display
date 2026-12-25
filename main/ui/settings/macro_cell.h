// A rectangle to touch with a few lines of text: an F-key, or a macro in a list.
#pragma once

#include <array>

#include "widgets/part.h"

namespace ui {

struct CellLine {
    char text[48] = {};
    float x = 0, y = 0;
    TextStyle style;
};

struct CellContent {
    lv_color_t face = color::kPanel;
    std::array<CellLine, 3> lines = {};
    int count = 0;

    void add(const char *text, float x, float y, const TextStyle &style);
};

// The name of a macro in one or two lines around y. One that transmits has the word TRANSMITS as second line
struct MacroNameStyle {
    float x, y, width;
    lv_color_t ink = color::kValue, warning = color::kTransmit;
};
void add_macro_name(CellContent &content, const char *name, bool transmits, const MacroNameStyle &style);

class MacroCell final : public Part {
public:
    // The index is handed to the action
    void create(lv_obj_t *parent, const Rect &face, const Rect &touch, int index, Callback<int> action);
    void show(const CellContent &content);
    void show_nothing();  // Also no touch

private:
    void draw(Painter &painter) const override;
    static void on_press(void *cell);

    Rect face_ = {};
    int index_ = 0;
    Callback<int> action_;
    CellContent content_;
};

}  // namespace ui

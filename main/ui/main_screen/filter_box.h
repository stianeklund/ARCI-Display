// The filter in the top panel: its name and width, above a small picture where there is room. Touching it opens the
// filter choice.
#pragma once

#include <array>

#include "main_screen/layout.h"
#include "widgets/filter_graph.h"
#include "widgets/text_part.h"

namespace ui {

class FilterBox final : public Part {
public:
    struct Values {
        char name = 'A';              // FILTER A or B. '\0': not known
        const char *width_text = "";  // As "2.6k" or "500"
        FilterGraph::Values graph;
        bool listening = false;       // All of it is of the listening filter of the display: LISTEN A or B
    };

    struct Place {
        float x, width;
        float shape_y = 0, shape_height = 0;  // No height: no picture
        float line_y = main_layout::kFirstLineY;  // Of the name and the width
    };

    void create(lv_obj_t *parent, const Place &place);
    void set(const Values &values);
    void show(bool shown);  // With the width and the picture, which are parts beside this one

private:
    void draw(Painter &painter) const override;
    void set_name(char name, bool listening);

    float x_ = 0, width_ = 0, line_y_ = 0;
    std::array<char, 9> title_ = {};
    char name_ = 0;
    bool listening_ = false;
    TextPart width_text_;
    ShapeMask triangle_;
    FilterGraph graph_;
};

}  // namespace ui

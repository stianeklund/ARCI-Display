// The filter in the top panel: its name and width above a small picture. Touching it opens the filter choice.
#pragma once

#include <array>

#include "widgets/filter_graph.h"
#include "widgets/text_part.h"

namespace ui {

class FilterBox final : public Part {
public:
    struct Values {
        char name = 'A';              // FILTER A or B. '\0': not known
        const char *width_text = "";  // As "2.6k" or "500"
        FilterGraph::Values graph;
        bool graph_hidden = false;  // Something else stands in its place
    };

    struct Place {
        float x, width;
        float shape_y, shape_height;
    };

    void create(lv_obj_t *parent, const Place &place);
    void set(const Values &values);

private:
    void draw(Painter &painter) const override;
    void set_name(char name);

    float x_ = 0, width_ = 0;
    std::array<char, 9> title_ = {};
    TextPart width_text_;
    ShapeMask triangle_;
    FilterGraph graph_;
};

}  // namespace ui

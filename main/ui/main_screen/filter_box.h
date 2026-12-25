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
    };

    void create(lv_obj_t *parent);
    void set(const Values &values);

private:
    void draw(Painter &painter) const override;
    void set_name(char name);

    std::array<char, 9> title_ = {};
    TextPart width_;
    ShapeMask triangle_;
    FilterGraph graph_;
};

}  // namespace ui

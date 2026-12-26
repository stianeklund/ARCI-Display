// A word that is a lamp and a key, with a bar as wide as the word. For DATA, SPLIT, RIT and XIT where they have no column.
#pragma once

#include "main_screen/bottom_values.h"
#include "widgets/part.h"

namespace ui {

class LampWord final : public Part {
public:
    static constexpr TextSize kSize = TextSize::k20;

    struct Place {
        float x, y;
        float bar_y;
        Rect touch;
    };

    // word must stay valid
    void create(lv_obj_t *parent, const char *word, const Place &place, BottomKey key, Weight weight,
                Callback<BottomKey> on_press);
    void show(const BottomLook &look);
    void move_to(float x);

private:
    void draw(Painter &painter) const override;

    const char *word_ = "";
    Weight weight_ = Weight::Bold;
    float width_ = 0;
    Place place_ = {};
    BottomLook look_ = {};
    BottomKey key_ = BottomKey::Data;
    Callback<BottomKey> on_press_;
};

}  // namespace ui

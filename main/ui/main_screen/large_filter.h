// The large receive filter in place of the bottom row: a ruler with both edges and the notch, which a finger can pull.
// With keys it lies inside the frame of the strip, which has the name, CLOSE and the time in which touch is ignored.
#pragma once

#include "main_screen/large_filter_layout.h"
#include "main_screen/strip_option.h"
#include "widgets/filter_shape.h"
#include "widgets/key.h"

namespace ui {

class LargeFilter final : public Part {
public:
    struct Actions {
        Callback<FilterHandle> hold;       // A finger takes a handle. It has not changed anything yet
        Callback<float, float> pull;       // As FilterEditor::pull()
        Action release;                    // Also when the handle disappears under the finger
        Callback<int> choose_filter;       // 0 is A, 1 is B
        Callback<int> choose_notch;        // OFF AUTO MAN WIDE
        Callback<int> step_notch;          // -1 or 1. Repeats while held
        Action ignore_touch;               // The form for a knob has come or gone. The strip does it for the others
        Action listen;                     // The key LISTEN
    };

    // Directly after the strip: it lies on the strip, but below what makes it ignore touch
    void create(lv_obj_t *screen, const Actions &actions);
    void show(const LargeFilterData &data);

    std::span<const LargeFilterLayout::Zone> touch() const { return layout_.touch(); }

private:
    static constexpr int kFilterKeys = 2, kNotchKeys = 4;

    void draw(Painter &painter) const override;
    void draw_ruler(Painter &painter) const;
    void make_shapes(const LargeFilterLayout &old, bool all);
    void redraw_changes(const LargeFilterLayout &old);
    void create_keys();
    void show_keys(bool other_form);
    template <int kSteps>
    static void step_notch(void *filter) { static_cast<LargeFilter *>(filter)->actions_.step_notch(kSteps); }
    static void on_touch(lv_event_t *event);
    void press(float x);
    void pull(float x);
    void let_go();

    LargeFilterData data_;
    LargeFilterLayout layout_;
    FilterShape shape_;
    std::array<ShapeMask, LargeFilterLayout::kLines> grips_;
    std::array<StripCell, kFilterKeys> filter_keys_;
    std::array<StripCell, kNotchKeys> notch_keys_;
    StripCell listen_key_;
    Key minus_, plus_;
    Actions actions_;

    // The finger counts from where it came down, so a touch alone changes nothing
    struct Pull {
        LargeFilterLayout::Zone zone;  // Without a handle: no finger
        bool moved = false;
        float from_x = 0;
    } pull_;
};

}  // namespace ui

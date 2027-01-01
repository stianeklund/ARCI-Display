// The block beside the filter, with one large meter: the S meter over the last minute, or power and SWR of the last
// transmission. It takes no touch.
#pragma once

#include <array>
#include <cstdint>

#include "main_screen/main_screen_choices.h"
#include "main_screen/top_layout.h"
#include "widgets/text_part.h"

namespace ui {

class BesideBlock final : public Part {
public:
    // S meter dots for each second, the oldest first. Nothing is drawn for 0 or less
    using History = std::array<int8_t, top_layout::half::kHistoryColumns>;
    struct Values {
        BesideFilter kind = BesideFilter::Signal;
        History history = {};
        const char *power = "\xE2\x80\x93", *swr = "\xE2\x80\x93";  // A dash: nothing was sent yet
    };

    void create(lv_obj_t *parent);
    void set(const Values &values);

private:
    void draw(Painter &painter) const override;
    void draw_history(Painter &painter) const;
    void redraw_history(const History &next);

    BesideFilter kind_ = BesideFilter::Signal;
    History history_ = {};
    TextPart power_, swr_;
};

}  // namespace ui

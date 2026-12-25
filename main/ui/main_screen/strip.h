// The frame over the bottom row where one of a few options is chosen, with the name of the choice and CLOSE at the right.
// After it opens or closes, the lower part of the screen ignores touch for 400 ms.
#pragma once

#include <array>

#include "main_screen/strip_option.h"

namespace ui {

struct StripData {
    const char *name = "";  // Copied. Empty: the strip is closed
    std::array<StripOption, 3> options;
};

class Strip : public Part {
public:
    ~Strip() override;

    // It must be created last: it covers the rows below it
    void create(lv_obj_t *screen, Callback<int> choose, Action close);
    void show(const StripData &data);

    // The same 400 ms again. For when a touch would now do something else than a moment ago
    void ignore_touch();

private:
    void lay_out(const StripData &data);
    void on_touch(int option);
    bool ignores_touch() const { return lv_obj_is_clickable(guard_.obj()); }
    void draw(Painter &painter) const override;

    std::array<StripCell, std::tuple_size_v<decltype(StripData::options)>> cells_;
    TouchArea close_;
    TouchArea guard_;  // On top of everything here while touch is ignored. It keeps a finger until it is lifted
    lv_timer_t *guard_end_ = nullptr;
    Callback<int> choose_;
    char name_[16] = "";
};

}  // namespace ui

// One word above the frequency, the lamp of a console key: the word, a bar below it, and a triangle if it opens a strip.
#pragma once

#include <cstdint>

#include "theme/shape_mask.h"
#include "theme/typography.h"
#include "widgets/part.h"

namespace ui {

enum class FunctionKey : uint8_t { Vox, Xvtr, Tuner, Proc, Preamp, Attenuator, Notch, NoiseReduction, NoiseBlanker };

enum class LampState : uint8_t {
    Off,
    On,
    OnWithoutEffect,  // Grey word, amber bar: a receive function during transmit
    Busy,             // Red: the tuner is tuning
    Blocked,          // Cannot work in this mode: no bar and no triangle. A touch on one with a strip still says why
};

class FunctionWord : public Part {
public:
    void create(lv_obj_t *parent, FunctionKey key, Callback<FunctionKey> on_press);
    void show(const char *text, LampState state, bool touch);

private:
    void draw(Painter &painter) const override;
    void lay_out();

    char text_[12] = "";
    LampState state_ = LampState::Blocked;
    bool wants_triangle_ = false;  // It gets one when there is room
    bool has_triangle_ = false;
    TextSize size_ = TextSize::k20;
    float text_x_ = 0;
    ShapeMask triangle_;
    FunctionKey key_ = FunctionKey::Vox;
    Callback<FunctionKey> on_press_;
};

}  // namespace ui

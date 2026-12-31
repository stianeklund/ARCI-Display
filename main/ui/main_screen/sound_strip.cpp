#include "main_screen/sound_strip.h"

#include <cstdio>

#include "main_screen/layout.h"

namespace ui {
namespace {

using namespace main_layout;

// Two rows, as high as those of the other strips. From the left: the two values between their keys, then the two
// choices, then the speed above DEFAULTS. It ends where the options of a strip do
constexpr float kRowY = kBottomRowY + 10, kRowPitch = 52, kKeyHeight = 46;
constexpr float kTouchY = kBottomRowY + 3, kTouchHeight = (kHeight - kTouchY) / 2;
constexpr float kRight = kWidth - 112 - 14;  // Before CLOSE
constexpr float kSignWidth = 80, kValueWidth = 140, kGap = 6;
constexpr float kValueX = kMargin + kSignWidth + kGap, kPlusX = kValueX + kValueWidth + kGap;
constexpr float kChoiceX = kPlusX + kSignWidth + 18, kChoiceWidth = 182;
constexpr float kLastX = kChoiceX + kChoiceWidth + 18, kLastWidth = kRight - kLastX;  // The speed and DEFAULTS
constexpr float kBetween = 9;  // Half of the wider gap

constexpr float row_y(int row) { return kRowY + static_cast<float>(row) * kRowPitch; }
constexpr float touch_y(int row) { return kTouchY + static_cast<float>(row) * kTouchHeight; }

constexpr int place(SoundKey key) { return static_cast<int>(key); }

constexpr const char *kAveragingNames[] = {"OFF", "LOW", "MEDIUM", "HIGH"};  // In the order of SoundAveraging
constexpr const char *kFlattenNames[] = {"OFF", "ON", "AUTO"};               // In the order of SoundFlatten
constexpr const char *kSpeedNames[] = {"FAST", "SLOW", "LONG", "RAPID"};     // In the order of SoundSpeed

StripCell::Place cell_place(float x, float width, int row, TextSize size = TextSize::k24) {
    return {{x, row_y(row), width, kKeyHeight}, {x - kBetween, touch_y(row), width + 2 * kBetween, kTouchHeight}, size};
}

}  // namespace

void format_sound_gain(int db, char *out, size_t size) { std::snprintf(out, size, db == 0 ? "%d dB" : "%+d dB", db); }

void SoundStrip::create(lv_obj_t *strip, Callback<int> choose) {
    choose_ = choose;
    create_part(strip, {0, kBottomRowY, kRight + kBetween, kHeight - kBottomRowY});
    static constexpr void (*kSteps[])(void *) = {on_key<SoundKey::GainDown>, on_key<SoundKey::GainUp>,
                                                on_key<SoundKey::ContrastDown>, on_key<SoundKey::ContrastUp>};
    for (int i = 0; i < static_cast<int>(steps_.size()); i++) {
        const int row = i / 2;
        const bool plus = i % 2 != 0;
        const float x = plus ? kPlusX : kMargin, touch_x = plus ? kPlusX - kGap / 2 : 0;
        const float touch_end = plus ? kChoiceX - kBetween : kMargin + kSignWidth + kGap / 2;
        steps_[i].create(obj(), {x, row_y(row), kSignWidth, kKeyHeight},
                         {touch_x, touch_y(row), touch_end - touch_x, kTouchHeight});
        steps_[i].set_sign(plus ? KeySign::Plus : KeySign::Minus);
        steps_[i].set_repeating_action({kSteps[i], this});
    }
    for (int i = 0; i < static_cast<int>(cells_.size()); i++) cells_[i].create(obj(), place(SoundKey::Averaging) + i, choose);
    lv_obj_set_hidden(obj(), true);
}

void SoundStrip::show(const SoundStripData &data) {
    if (!data.open && !data_.open) return;
    if (data.open && data_.open && data == data_) return;
    lv_obj_set_hidden(obj(), !data.open);
    if (!data.open) {
        data_.open = false;
        return;
    }
    if (data.gain_db != data_.gain_db) redraw({kValueX, row_y(0), kValueWidth, kKeyHeight});
    if (data.contrast != data_.contrast) redraw({kValueX, row_y(1), kValueWidth, kKeyHeight});
    data_ = data;

    const bool can[] = {data.gain_db > -kSoundGainMost, data.gain_db < kSoundGainMost, data.contrast > 0,
                        data.contrast < kSoundContrastMost};
    for (int i = 0; i < static_cast<int>(steps_.size()); i++) {
        steps_[i].set_look(can[i] ? KeyLook::Plain : KeyLook::Dim, can[i]);
        steps_[i].set_marked(data.marked == i);
    }
    const bool averaged = data.averaging != SoundAveraging::Off;
    cells_[0].show({.label = kAveragingNames[static_cast<int>(data.averaging)], .note = "AVERAGING", .chosen = averaged,
                    .marked = data.marked == place(SoundKey::Averaging)},
                   cell_place(kChoiceX, kChoiceWidth, 0));
    cells_[1].show({.label = kFlattenNames[static_cast<int>(data.flatten)], .note = "FLATTEN",
                    .chosen = data.flatten != SoundFlatten::Off,
                    .marked = data.marked == place(SoundKey::Flatten)},
                   cell_place(kChoiceX, kChoiceWidth, 1));
    cells_[2].show({.label = kSpeedNames[static_cast<int>(data.speed)], .note = "SPEED",
                    .chosen = data.speed != SoundSpeed::Fast,
                    .marked = data.marked == place(SoundKey::Speed)},
                   cell_place(kLastX, kLastWidth, 0));
    cells_[3].show({.label = "DEFAULTS", .marked = data.marked == place(SoundKey::Defaults)},
                   cell_place(kLastX, kLastWidth, 1, TextSize::k22));
}

void SoundStrip::draw(Painter &painter) const {
    char gain[12], contrast[4];
    format_sound_gain(data_.gain_db, gain, sizeof gain);
    std::snprintf(contrast, sizeof contrast, "%d", data_.contrast);
    const char *const names[] = {"GAIN", "CONTRAST"}, *const values[] = {gain, contrast};
    for (int row = 0; row < 2; row++) {
        const float y = row_y(row) + kKeyHeight / 2;
        painter.text(names[row], kValueX + 4, y, {.size = TextSize::k16, .color = color::kIdle, .weight = Weight::Wide});
        painter.text(values[row], kValueX + kValueWidth - 4, y,
                     {.size = TextSize::k22, .color = color::kValue, .align = Align::Right, .weight = Weight::Wide});
    }
}

}  // namespace ui

// The keys of the strip WATERFALL: how the picture of the sound is drawn. They lie in the frame of the strip, which
// has its name and CLOSE, so that the picture above goes on and shows each change.
#pragma once

#include <array>
#include <cstddef>

#include "main_screen/main_screen_choices.h"
#include "main_screen/strip_option.h"
#include "widgets/key.h"

namespace ui {

// The number of a key in the callback, and where the knob is
enum class SoundKey : int { GainDown, GainUp, ContrastDown, ContrastUp, Averaging, Flatten, Speed, Defaults };
inline constexpr int kSoundKeys = 8;

struct SoundStripData {
    bool open = false;
    int gain_db = 0;
    int contrast = kSoundContrastDefault;
    SoundAveraging averaging = SoundAveraging::Off;
    SoundFlatten flatten = SoundFlatten::Auto;
    SoundSpeed speed = SoundSpeed::Fast;
    int marked = -1;  // A SoundKey, by the knob. -1: none

    bool operator==(const SoundStripData &) const = default;
};

void format_sound_gain(int db, char *out, size_t size);  // As the settings show it

class SoundStrip : public Part {
public:
    void create(lv_obj_t *strip, Callback<int> choose);
    void show(const SoundStripData &data);

private:
    void draw(Painter &painter) const override;
    template <SoundKey key>
    static void on_key(void *strip) {
        static_cast<SoundStrip *>(strip)->choose_(static_cast<int>(key));
    }

    std::array<Key, 4> steps_;     // In the order of SoundKey
    std::array<StripCell, 4> cells_;
    Callback<int> choose_;
    SoundStripData data_;
};

}  // namespace ui

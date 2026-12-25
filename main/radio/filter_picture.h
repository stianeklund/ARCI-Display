// Where the edges of the receive filter stand in its picture.
#pragma once

namespace radio {

struct FilterPicture {
    int low_hz = 0, high_hz = 0;
    int full_scale_hz = 3600;  // At the right end of the base line

    bool operator==(const FilterPicture &) const = default;
};

// cat_mode is P1 of MD. FSK has the edges around the CW pitch as CW has, and is drawn at its own, higher tones
constexpr FilterPicture filter_picture(int cat_mode, int low_hz, int high_hz) {
    constexpr int kFskShiftHz = 1500;
    switch (cat_mode) {
        case 3:  // CW
        case 7:  // CW-R
            return {low_hz, high_hz, 1800};
        case 6:  // FSK
        case 9:  // FSK-R
            return {low_hz + kFskShiftHz, high_hz + kFskShiftHz, 3600};
        case 4:  // FM
        case 5:  // AM
            return {low_hz, high_hz, 5000};
        default: return {low_hz, high_hz, 3600};
    }
}

}  // namespace radio

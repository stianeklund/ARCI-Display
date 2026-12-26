// What the strips offer. The number of an option in the callback of the strip is its place in these lists.
#pragma once

#include <optional>
#include <span>

#include "main_screen/strip.h"

namespace ui {

// chosen: the place of the option that is on. -1: none, or not known yet
StripData mode_strip(int chosen, std::optional<bool> data);  // LSB USB CW CW-R FSK FSK-R AM FM. DATA is StripData::kExtra
                                                             // data is empty where the mode has no DATA
StripData agc_strip(int chosen);              // SLOW FAST OFF
StripData noise_reduction_strip(int chosen);  // OFF NR1 NR2
StripData noise_blanker_strip(int chosen);    // OFF NB1 NB2 NB3
StripData filter_strip(int chosen);           // A B. Without the large filter
StripData band_strip(int chosen);             // 160 80 60 40 30 20 17 15 12 10 6. TYPE is StripData::kExtra

StripData connector_strip(int chosen);        // ANT 1 ANT 2
StripData antenna_strip(std::span<const char *const> names, int chosen, bool answers);  // Those of the antenna server

struct FKeyMacro {
    const char *name = nullptr;  // Null: the key has no macro
    bool transmits = false;
};
inline constexpr int kFKeys = 6;
StripData f_keys_strip(std::span<const FKeyMacro, kFKeys> macros, bool answers);  // answers: ARCI tells what they are

// The keys to type a frequency. What is typed stands in FieldData::typed
StripData frequency_strip();
inline constexpr int kDeleteKey = 11, kSetKey = 12;
char typed_character(int option);  // A digit or the point. 0 for DEL and SET

}  // namespace ui

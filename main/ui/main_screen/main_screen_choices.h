// How the main screen looks and what can be touched. The user chooses it in the settings, where the numbers are saved.
// The picture of the sound can also be changed on the main screen.
#pragma once

#include <cstdint>

namespace ui {

// The other VFO below the main frequency
enum class SecondVfoShown : uint8_t {
    InSplit = 0,
    Always = 1,
};

enum class MetersAtTop : uint8_t {
    OneLarge = 0,  // One meter in the left half. The right half shows the filter, the other meters or the value being turned
    Three = 1,     // S or power, ALC and SWR below each other, with the filter always beside them
};

// The block beside the filter, with one large meter
enum class BesideFilter : uint8_t {
    Signal = 0,  // The S meter of the last minute
    LastTx = 1,  // Power and SWR of the last transmission
};

enum class AntennaTouch : uint8_t {
    ShowOnly = 0,
    TouchKey = 1,  // Opens the strip with the antennas
};

// The macros above the keys F1 to F6 of the console
enum class KeyNamesShown : uint8_t {
    Off = 0,
    Press = 1,
    PressAndHold = 2,  // Two lines, so the settings stand on one line and SPLIT, RIT and XIT beside the second frequency
    TouchKey = 3,      // No names. The word F-KEYS beside one large meter opens the macros
};

// Whether names of the macros stand at the bottom of the screen
constexpr bool names_at_bottom(KeyNamesShown names) {
    return names == KeyNamesShown::Press || names == KeyNamesShown::PressAndHold;
}

// The received sound below the frequencies
enum class Waterfall : uint8_t {
    Off = 0,
    Small = 1,  // Both frequencies small in one row above it
    Large = 2,  // The frequencies in the top panel, so that it is higher
};

// The settings below the frequencies and the small received sound
enum class DeckSize : uint8_t {
    Slim = 0,  // On one line, so that the sound is higher
    Tall = 1,  // In two lines with headings
};

// The picture of the sound, curve and waterfall. Gain moves its black level, contrast narrows the range up to white
inline constexpr int kSoundGainMost = 12;  // dB, to both sides
inline constexpr int kSoundContrastMost = 10, kSoundContrastDefault = 5;

enum class SoundAveraging : uint8_t {
    Off = 0,
    Low = 1,
    Medium = 2,
    High = 3,
};

// Whether the noise is evened out over the filter. Auto does it in the DATA modes, where nobody judges a voice by the
// picture. It came last: the settings store the number
enum class SoundFlatten : uint8_t {
    Off = 0,
    On = 1,
    Auto = 2,
};

// As every screen offers them
inline constexpr SoundFlatten kSoundFlattens[] = {SoundFlatten::Off, SoundFlatten::Auto, SoundFlatten::On};

constexpr int sound_flatten_place(SoundFlatten flatten) {
    int place = 0;
    while (kSoundFlattens[place] != flatten) place++;
    return place;
}

// Of the waterfall: how much of the noise is darkened. The numbers are those of sound_scope::Tuning::cleaning
enum class SoundCleaning : uint8_t {
    Off = 0,
    Low = 1,
    High = 2,
};

// Of the waterfall: a slow one takes half as many rows, so that it holds twice as much, a long one about a row in a
// quarter of a second, so that it holds over a minute, a rapid one twice as many as a fast one. In the order of
// sound_scope::Speed. Rapid came last: the settings store the number
enum class SoundSpeed : uint8_t {
    Fast = 0,
    Slow = 1,
    Long = 2,
    Rapid = 3,
};

// As every screen offers them
inline constexpr SoundSpeed kSoundSpeeds[] = {SoundSpeed::Rapid, SoundSpeed::Fast, SoundSpeed::Slow, SoundSpeed::Long};

constexpr int sound_speed_place(SoundSpeed speed) {
    int place = 0;
    while (kSoundSpeeds[place] != speed) place++;
    return place;
}

// Of the waterfall. In the order of sound_scope::Colors
enum class SoundColors : uint8_t {
    Blue = 0,
    Classic = 1,
};

// Where the listening filter is heard while LISTEN is on: in the speaker, and in what the PC records over USB
enum class ListenSound : uint8_t {
    Filtered = 0,
    Wide = 1,  // All of the radio's sound, as without LISTEN
};

// How far the radio is opened in SSB while LISTEN is on, and so how far the waterfall shows
enum class ListenView : uint8_t {
    Voice = 0,  // Up to 3400 Hz
    Wide = 1,   // Up to 5000 Hz
};

// The settings below the frequency stand on one line, not in columns. The received sound then reaches down to it.
// The deck size only counts with Waterfall::Small: the large sound always has the line
constexpr bool has_bottom_line(KeyNamesShown names, Waterfall waterfall, DeckSize deck) {
    return names == KeyNamesShown::PressAndHold || waterfall == Waterfall::Large ||
           (waterfall == Waterfall::Small && deck == DeckSize::Slim);
}

// SPLIT, RIT, XIT and their offset have a place in the field. Else they stand on the line, or in their columns
constexpr bool has_shift_words(KeyNamesShown names, Waterfall waterfall) {
    return names == KeyNamesShown::PressAndHold && waterfall != Waterfall::Large;
}

}  // namespace ui

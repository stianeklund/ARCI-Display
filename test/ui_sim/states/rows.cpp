#include <cstring>

#include "states.h"

namespace {

using ui::FunctionKey;
using ui::LampState;
using ui::RadioState;

constexpr auto Off = LampState::Off, On = LampState::On, Idle = LampState::OnWithoutEffect, Busy = LampState::Busy,
               Blocked = LampState::Blocked;

// Only what differs from "SSB receive", as in the scenarios of the design
struct Scene {
    const char *name;
    RadioState radio = RadioState::Receive;
    LampState vox = Off, xvtr = Off, tuner = On, proc = Off, preamp = On, attenuator = Off, notch = Off, nr = On, nb = On;
    const char *vox_text = nullptr, *proc_text = nullptr, *notch_text = nullptr, *nr_text = "NR1", *nb_text = "NB1";
    const char *mode = "USB", *band = "20 m", *agc = "SLOW", *antenna = "Triband";
    bool data_available = true, data = false, rit = false, xit = false;
    const char *split = nullptr, *offset = "0";
};

const Scene kScenes[] = {
    {.name = "SSB_receive"},
    {.name = "SSB_transmit", .radio = RadioState::Transmit, .preamp = Idle, .nr = Idle, .nb = Idle},
    {.name = "Transmit_with_PROC", .radio = RadioState::Transmit, .proc = On, .preamp = Idle, .nr = Idle, .nb = Idle},
    {.name = "CW_with_RIT", .vox = On, .nr = Off, .vox_text = "BK-IN", .proc_text = "CARR", .nr_text = nullptr, .mode = "CW",
     .band = "40 m", .antenna = "Inverted V", .data_available = false, .rit = true, .offset = "+0.12"},
    {.name = "Split_CW", .vox = On, .nr = Off, .vox_text = "BK-IN", .proc_text = "CARR", .nr_text = nullptr, .mode = "CW",
     .band = "40 m", .antenna = "Inverted V", .data_available = false, .rit = true, .split = "+4.7", .offset = "\u22120.12"},
    {.name = "Turn_NR2_speed", .nr_text = "NR2"},
    {.name = "CW_transmit", .radio = RadioState::Transmit, .vox = On, .preamp = Idle, .nr = Off, .nb = Idle, .vox_text = "BK-IN",
     .proc_text = "CARR", .nr_text = nullptr, .mode = "CW", .band = "40 m", .antenna = "Inverted V", .data_available = false,
     .rit = true, .offset = "+0.12"},
    {.name = "FT8_receive", .proc = Blocked, .nr = Off, .nb = Off, .nr_text = nullptr, .nb_text = nullptr, .agc = "FAST",
     .data = true},
    {.name = "FT8_transmit", .radio = RadioState::Transmit, .proc = Blocked, .preamp = Idle, .nr = Off, .nb = Off, .nr_text = nullptr,
     .nb_text = nullptr, .agc = "FAST", .data = true},
    {.name = "High_SWR", .radio = RadioState::Transmit, .preamp = Idle, .nr = Idle, .nb = Idle},
    {.name = "Tuning", .radio = RadioState::Transmit, .tuner = Busy, .preamp = Idle, .nr = Idle, .nb = Idle},
    {.name = "Long_names", .antenna = "Long wire to the north"},
    {.name = "Choose_tuner_out", .tuner = Off},
    {.name = "Turn_notch", .notch = On},
    {.name = "Set_notch_in_CW", .vox = On, .notch = On, .nr = Off, .vox_text = "BK-IN", .proc_text = "CARR", .nr_text = nullptr,
     .mode = "CW", .band = "40 m", .antenna = "Inverted V", .data_available = false, .rit = true, .offset = "+0.12"},
    {.name = "Everything_on", .vox = On, .xvtr = On, .proc = Blocked, .attenuator = On, .notch = On, .notch_text = "A.NOTCH",
     .nr_text = "NR2", .nb_text = "NB3", .mode = "FSK-R", .band = "6 m", .antenna = "Fan Dipole", .data_available = false,
     .rit = true, .xit = true, .split = "+10.0", .offset = "\u22121.23"},
    {.name = "FM_receive", .notch = Blocked, .mode = "FM"},
    {.name = "FSK_receive", .proc = Blocked, .mode = "FSK", .data_available = false},
    {.name = "Link_lost", .radio = RadioState::NoLink},
    {.name = "Radio_off", .radio = RadioState::Off},
    {.name = "Nothing_known", .tuner = Off, .preamp = Off, .nr = Off, .nb = Off, .nr_text = nullptr, .nb_text = nullptr,
     .mode = "---", .band = "\u2013", .agc = "---", .antenna = "---", .data_available = false},
    {.name = "Memory_channel", .notch = Blocked, .mode = "FM", .band = "6 m", .antenna = "Fan Dipole"},
    {.name = "Largest_offsets", .antenna = "2", .rit = true, .xit = true, .split = "+198", .offset = "\u22129.99"},
    {.name = "Lowest_frequency", .mode = "LSB", .band = "\u2013"},
    {.name = "Split_pile_up", .split = "+7.3"},
    {.name = "Split_with_RIT", .rit = true, .split = "+7.3", .offset = "+0.12"},
    // Every word of the bottom line at its widest
    {.name = "Longest_line", .mode = "FSK-R", .band = "160 m", .antenna = "Long wire to the north", .data = true, .rit = true,
     .xit = true, .split = "+198", .offset = "\u22129.99"},
    {.name = "Split_transmit", .radio = RadioState::Transmit, .preamp = Idle, .nr = Idle, .nb = Idle, .split = "+7.3"},
};

// States that look like another one here
constexpr const char *kSame[][2] = {
    {"Outline_filter_with_notch", "Turn_notch"},
    {"Turn_CW_speed", "CW_with_RIT"},
    {"Turn_RIT", "CW_with_RIT"},
    {"PROC_level_on_transmit", "Transmit_with_PROC"},
    {"Turn_RF_power_at_high_SWR", "High_SWR"},
    {"Turn_CW_carrier_on_transmit", "CW_transmit"},
    {"Turn_RIT_on_transmit", "CW_transmit"},
    {"Turn_CW_speed_on_transmit", "CW_transmit"},
    {"Turn_PROC_output_on_transmit", "Transmit_with_PROC"},
    {"Refused_on_air", "SSB_transmit"},
    {"Choose_tuner_refused_on_air", "SSB_transmit"},
    {"Refused_without_link", "Link_lost"},
    {"Remote_lost", "Link_lost"},
    {"Choose_tuner_while_tuning", "Tuning"},
    {"Filter_by_touch_in_CW", "CW_with_RIT"},
    {"Turn_CW_width", "CW_with_RIT"},
    {"Turn_high_cut_on_transmit", "SSB_transmit"},
    {"Filter_by_touch_with_notch", "Turn_notch"},
    {"Set_notch_by_touch", "Turn_notch"},
    {"Set_wide_notch_near_an_edge", "Turn_notch"},
    {"Choose_mode_in_CW", "CW_with_RIT"},
    {"Choose_NR_off", "CW_with_RIT"},
    {"Choose_mode_with_DATA_on", "FT8_receive"},
    {"Choose_AGC_on_transmit", "SSB_transmit"},
    {"Choose_AGC_on_transmit_turn_low_cut", "SSB_transmit"},
    {"Choose_band_refused_on_air", "SSB_transmit"},
    {"Choose_tuner_split_pile_up", "Split_pile_up"},
    {"Choose_tuner_split_transmit", "Split_transmit"},
};

const Scene &find_scene(const char *name) {
    for (const auto &same : kSame) {
        if (std::strcmp(same[0], name) == 0) name = same[1];
    }
    for (const Scene &scene : kScenes) {
        if (std::strcmp(scene.name, name) == 0) return scene;
    }
    return kScenes[0];
}

}  // namespace

ui::FunctionRowValues function_row_state(const char *state) {
    const Scene &s = find_scene(state);
    return {.words = {{{s.vox, s.vox_text},
                       {s.xvtr},
                       {s.tuner},
                       {s.proc, s.proc_text},
                       {s.preamp},
                       {s.attenuator},
                       {s.notch, s.notch_text},
                       {s.nr, s.nr_text},
                       {s.nb, s.nb_text}}},
            .radio = s.radio,
            .strip_open = strip_open(state)};
}

ui::BottomValues bottom_row_state(const char *state) {
    const Scene &s = find_scene(state);
    if (std::strcmp(state, "Nothing_known") == 0) {
        return {.radio = s.radio, .mode = s.mode, .band = s.band, .agc = s.agc, .antenna = s.antenna};
    }
    return {.radio = s.radio,
            .mode = s.mode,
            .band = s.band,
            .agc = s.agc,
            .antenna = s.antenna,
            .data_available = s.data_available,
            .agc_available = std::strcmp(s.mode, "FM") != 0,
            .data = s.data,
            .shifts = {.split = s.split != nullptr,
                       .rit = s.rit,
                       .xit = s.xit,
                       .split_offset = s.split != nullptr ? s.split : "",
                       .offset = s.offset}};
}

ui::KeyNamesValues key_names_state(const char *state) {
    if (std::strcmp(state, "Long_names") == 0) {
        return {.pressed = {"CQ CONTEST FD", "ANTENNA TUNING", "40M FT8 DATA", "TNX 73", "Nattnett p\u00e5 80m", nullptr},
                .held = {"CQ CONTEST LONG ONE", "\u00d8stfold nettet kl 21", "20M CW", "MEMORY KEYER FOUR", nullptr, "SPLIT UP FIVE"},
                .radio = RadioState::Receive};
    }
    return {.pressed = {"20M FT8", "10M FT8", "30M CW", "CQ CALL", "TNX 73", nullptr},
            .held = {"40M FT8", nullptr, "20M CW", "CQ CONTEST", nullptr, nullptr},
            .radio = find_scene(state).radio};
}

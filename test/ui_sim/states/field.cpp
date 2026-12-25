#include <cstring>

#include "states.h"

namespace {

struct State {
    const char *name;
    ui::FieldData data;
};

using ui::RadioState;
constexpr auto Receive = RadioState::Receive, Transmit = RadioState::Transmit;

// What the radio logic gives for each state of the mockup. States that are not named here look like the first one
constexpr State kStates[] = {
    {"SSB_receive", {.radio = Receive, .main_hz = 14195000, .second_hz = 14200000}},
    {"SSB_transmit", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Transmit_with_PROC", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"PROC_level_on_transmit", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"High_SWR", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Turn_RF_power_at_high_SWR", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Tuning", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"CW_with_RIT", {.radio = Receive, .main_hz = 7025420, .second_hz = 7030000}},
    {"Turn_RIT", {.radio = Receive, .main_hz = 7025420, .second_hz = 7030000}},
    {"Turn_CW_speed", {.radio = Receive, .main_hz = 7025420, .second_hz = 7030000}},
    {"Split_CW", {.radio = Receive, .split = true, .main_hz = 7025180, .second_hz = 7030000}},
    {"Turn_CW_carrier_on_transmit", {.radio = Transmit, .main_hz = 7025300, .second_hz = 7030000}},
    {"Turn_RIT_on_transmit", {.radio = Transmit, .main_hz = 7025300, .second_hz = 7030000}},
    {"Turn_CW_speed_on_transmit", {.radio = Transmit, .main_hz = 7025300, .second_hz = 7030000}},
    {"Turn_low_cut_on_transmit", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Turn_PROC_output_on_transmit", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"CW_transmit", {.radio = Transmit, .main_hz = 7025300, .second_hz = 7030000}},
    {"FT8_receive", {.radio = Receive, .main_hz = 14074000, .second_hz = 14080000}},
    {"FT8_transmit", {.radio = Transmit, .main_hz = 14074000, .second_hz = 14080000}},
    {"Split_pile_up", {.radio = Receive, .split = true, .main_hz = 14195000, .second_hz = 14202300}},
    {"Split_transmit",
     {.radio = Transmit, .split = true, .main_hz = 14202300, .second_hz = 14195000, .main_vfo = 'B', .second_vfo = 'A'}},
    {"Choose_tuner_split_pile_up", {.radio = Receive, .split = true, .main_hz = 14195000, .second_hz = 14202300}},
    {"Choose_tuner_split_transmit",
     {.radio = Transmit, .split = true, .main_hz = 14202300, .second_hz = 14195000, .main_vfo = 'B', .second_vfo = 'A'}},
    {"VFO_B_active", {.radio = Receive, .main_hz = 14200000, .second_hz = 14195000, .main_vfo = 'B', .second_vfo = 'A'}},
    {"Everything_on",
     {.radio = Receive, .split = true, .locked = true, .main_hz = 50311770, .second_hz = 50323000, .main_vfo = 'B', .second_vfo = 'A'}},
    {"Largest_offsets", {.radio = Receive, .split = true, .main_hz = 14140010, .second_hz = 14347500}},
    {"Lowest_frequency", {.radio = Receive, .main_hz = 475500, .second_hz = 1840000}},
    {"Memory_channel", {.radio = Receive, .main_hz = 51810000, .second_hz = 14200000, .memory_channel = 12, .memory_name = "RV48"}},
    {"Hidden_second_VFO", {.radio = Receive, .main_hz = 14195000, .second_hz = 14200000, .second_shown = false}},
    {"Locked", {.radio = Receive, .locked = true, .main_hz = 14195000, .second_hz = 14200000}},
    {"Refused_when_locked", {.radio = Receive, .locked = true, .main_hz = 14195000, .second_hz = 14200000}},
    {"Choose_tuner_refused_when_locked", {.radio = Receive, .locked = true, .main_hz = 14195000, .second_hz = 14200000}},
    {"Choose_tuner_while_tuning", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Choose_tuner_refused_on_air", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Refused_on_air", {.radio = Transmit, .main_hz = 14195000, .second_hz = 14200000}},
    {"Refused_without_link", {.radio = RadioState::NoLink, .main_hz = 14195000, .second_hz = 14200000}},
    {"Link_lost", {.radio = RadioState::NoLink, .main_hz = 14195000, .second_hz = 14200000}},
    {"Radio_off", {}},
    {"Nothing_known", {.radio = Receive, .second_shown = false}},
};

}  // namespace

ui::FieldData field_state(const char *state) {
    ui::FieldData data = kStates[0].data;
    for (const State &one : kStates) {
        if (strcmp(one.name, state) == 0) data = one.data;
    }
    data.strip_open = strip_open(state);
    return data;
}

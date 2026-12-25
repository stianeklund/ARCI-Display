#include <cstring>

#include "states.h"

namespace {

constexpr const char *kStates[] = {
    "SSB_receive", "SSB_transmit", "Transmit_with_PROC", "PROC_level_on_transmit", "High_SWR", "Turn_RF_power_at_high_SWR",
    "Tuning", "Split_pile_up", "Split_transmit", "VFO_B_active", "CW_with_RIT", "CW_transmit", "FT8_receive", "FT8_transmit",
    "FM_receive", "FSK_receive", "Everything_on", "Largest_offsets", "Lowest_frequency", "Memory_channel", "Hidden_second_VFO",
    "Turn_AF_gain", "Turn_CW_speed", "Turn_RF_power", "Turn_RIT", "Turn_NR_level", "Turn_notch", "Outline_filter_with_notch",
    "Locked", "Refused_when_locked", "Refused_on_air", "Refused_without_link", "Link_lost", "Radio_off",
    "Choose_tuner", "Choose_tuner_out", "Choose_tuner_while_tuning", "Choose_tuner_refused_when_locked",
};

constexpr const char *kMessages[][2] = {
    {"Refused_when_locked", "LOCKED"},
    {"Refused_on_air", "ON AIR"},
    {"Refused_without_link", "LINK LOST"},
    {"Choose_tuner_refused_when_locked", "LOCKED"},
};

}  // namespace

const std::span<const char *const> kMainScreenStates = kStates;

void show_main_screen(ui::MainScreen &screen, const char *state) {
    screen.show_top(top_panel_state(state));
    screen.show_field(field_state(state));
    screen.show_functions(function_row_state(state));
    screen.show_bottom(bottom_row_state(state));
    screen.show_key_names(key_names_state(state));
    screen.show_strip(strip_state(state));
    const char *text = "";
    for (const auto &message : kMessages) {
        if (std::strcmp(message[0], state) == 0) text = message[1];
    }
    screen.show_message(text);
}

#include <cstring>

#include "states.h"

namespace {

constexpr const char *kStates[] = {
    "SSB_receive", "SSB_transmit", "Transmit_with_PROC", "PROC_level_on_transmit", "High_SWR", "Turn_RF_power_at_high_SWR",
    "Tuning", "Split_pile_up", "Split_transmit", "VFO_B_active", "CW_with_RIT", "CW_transmit", "FT8_receive", "FT8_transmit",
    "FM_receive", "FSK_receive", "Everything_on", "Largest_offsets", "Lowest_frequency", "Memory_channel", "Hidden_second_VFO",
    "Turn_AF_gain", "Turn_CW_speed", "Turn_RF_power", "Turn_RIT", "Turn_NR_level", "Turn_notch", "Outline_filter_with_notch",
    "Locked", "Refused_when_locked", "Refused_on_air", "Refused_without_link", "Link_lost", "Radio_off",
    "Choose_mode", "Choose_mode_in_CW", "Choose_mode_with_DATA_on", "Choose_mode_refused_when_locked",
    "Choose_mode_with_some_not_available", "Choose_AGC", "Choose_AGC_on_transmit", "Choose_NR", "Choose_NR_off", "Choose_NB",
    "Choose_filter", "Filter_by_touch", "Filter_by_touch_in_CW", "Filter_by_touch_with_notch", "Choose_notch",
    "Set_notch_by_touch", "Set_wide_notch_near_an_edge", "Set_notch_in_CW", "Turn_low_cut", "Turn_high_cut_on_transmit",
    "Turn_CW_width", "Choose_longest_names", "Choose_band", "Choose_band_160", "Choose_band_6", "Choose_band_refused_on_air",
    "Type_a_frequency", "Type_a_frequency_empty", "Type_a_frequency_complete", "Type_a_frequency_not_valid",
    "Choose_tuner", "Choose_tuner_out", "Choose_tuner_while_tuning", "Choose_tuner_refused_when_locked",

    "Large_SSB_receive", "Large_SSB_transmit", "Large_Transmit_with_PROC", "Large_High_SWR", "Large_Tuning",
    "Large_Split_pile_up", "Large_Split_transmit", "Large_Split_CW", "Large_CW_with_RIT", "Large_CW_transmit",
    "Large_FT8_transmit", "Large_FSK_receive", "Large_Muted", "Large_Turn_AF_gain", "Large_AF_gain_muted", "Large_Turn_CW_speed",
    "Large_Turn_RF_power", "Large_Turn_RIT", "Large_Turn_NR_level", "Large_Turn_NR2_speed", "Large_Set_notch",
    "Large_Turn_low_cut", "Large_PROC_level_on_transmit", "Large_Turn_PROC_output_on_transmit",
    "Large_Turn_CW_carrier_on_transmit", "Large_Turn_RIT_on_transmit", "Large_Turn_CW_speed_on_transmit",
    "Large_Turn_low_cut_on_transmit", "Large_Turn_RF_power_at_high_SWR", "Large_Link_lost", "Large_Radio_off",
    "Large_Choose_tuner", "Large_Choose_tuner_while_tuning", "Large_Choose_tuner_refused_when_locked",
    "Large_Choose_tuner_refused_on_air", "Large_Choose_tuner_turn_AF_gain", "Large_Choose_tuner_split_pile_up",
    "Large_Choose_tuner_split_transmit",
};

constexpr const char *kMessages[][2] = {
    {"Refused_when_locked", "LOCKED"},
    {"Refused_on_air", "ON AIR"},
    {"Refused_without_link", "LINK LOST"},
    {"Choose_tuner_refused_when_locked", "LOCKED"},
    {"Choose_mode_refused_when_locked", "LOCKED"},
    {"Choose_band_refused_on_air", "ON AIR"},
    {"Type_a_frequency_not_valid", "OUT OF RANGE"},
    {"Choose_tuner_refused_on_air", "ON AIR"},
};

constexpr char kLarge[] = "Large_";

}  // namespace

bool with_large_meter(const char *state) { return std::strncmp(state, kLarge, sizeof kLarge - 1) == 0; }
const char *without_large_meter(const char *state) { return with_large_meter(state) ? state + sizeof kLarge - 1 : state; }

const std::span<const char *const> kMainScreenStates = kStates;

void show_main_screen(ui::MainScreen &screen, const char *state) {
    screen.show_top(top_panel_state(state));
    const ui::LargeFilterData filter = large_filter_state(state);  // Closed beside one large meter
    state = without_large_meter(state);
    screen.show_field(field_state(state));
    screen.show_functions(function_row_state(state));
    screen.show_bottom(bottom_row_state(state));
    screen.show_key_names(key_names_state(state));
    screen.show_strip(strip_state(state));
    screen.show_large_filter(filter);
    const char *text = "";
    for (const auto &message : kMessages) {
        if (std::strcmp(message[0], state) == 0) text = message[1];
    }
    screen.show_message(text);
}

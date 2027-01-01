#include <cstring>

#include "states.h"

namespace {

constexpr const char *kStates[] = {
    "SSB_receive", "SSB_transmit", "Transmit_with_PROC", "PROC_level_on_transmit", "High_SWR", "Turn_RF_power_at_high_SWR",
    "Tuning", "Split_pile_up", "Split_transmit", "VFO_B_active", "CW_with_RIT", "CW_transmit", "FT8_receive", "FT8_transmit",
    "FM_receive", "FSK_receive", "Everything_on", "Largest_offsets", "Lowest_frequency", "Memory_channel",
    "Turn_AF_gain", "Turn_CW_speed", "Turn_RF_power", "Turn_RIT", "Turn_NR_level", "Turn_notch", "Outline_filter_with_notch",
    "Locked", "Refused_when_locked", "Refused_on_air", "Refused_without_link", "Link_lost", "Remote_lost", "Radio_off",
    "Choose_mode", "Choose_mode_in_CW", "Choose_mode_with_DATA_on", "Choose_mode_refused_when_locked",
    "Choose_mode_with_some_not_available", "Choose_AGC", "Choose_AGC_on_transmit", "Choose_NR", "Choose_NR_off", "Choose_NB",
    "Filter_by_touch", "Filter_by_touch_in_CW", "Filter_by_touch_with_notch", "Choose_notch",
    "Set_notch_by_touch", "Set_wide_notch_near_an_edge", "Set_notch_in_CW", "Turn_low_cut", "Turn_high_cut_on_transmit",
    "Turn_CW_width", "Choose_longest_names", "Choose_band", "Choose_band_160", "Choose_band_6", "Choose_band_refused_on_air",
    "Type_a_frequency", "Type_a_frequency_empty", "Type_a_frequency_complete", "Type_a_frequency_not_valid",
    "Choose_tuner", "Choose_tuner_out", "Choose_tuner_while_tuning", "Choose_tuner_refused_when_locked",

    "Large_SSB_receive", "Large_SSB_transmit", "Large_Transmit_with_PROC", "Large_High_SWR", "Large_Tuning",
    "Large_Split_pile_up", "Large_Split_transmit", "Large_Split_CW", "Large_CW_with_RIT", "Large_CW_transmit",
    "Large_FT8_transmit", "Large_FSK_receive", "Large_Muted", "Large_Turn_AF_gain", "Large_AF_gain_muted", "Large_Turn_CW_speed",
    "Large_Turn_RF_power", "Large_Turn_RIT", "Large_Turn_NR_level", "Large_Turn_NR2_speed", "Large_Turn_notch",
    "Large_Turn_low_cut", "Large_PROC_level_on_transmit", "Large_Turn_PROC_output_on_transmit",
    "Large_Turn_CW_carrier_on_transmit", "Large_Turn_RIT_on_transmit", "Large_Turn_CW_speed_on_transmit",
    "Large_Turn_high_cut_on_transmit", "Large_Turn_RF_power_at_high_SWR", "Large_Link_lost", "Large_Remote_lost", "Large_Radio_off",
    "Large_Choose_tuner", "Large_Choose_tuner_while_tuning", "Large_Choose_tuner_refused_when_locked",
    "Large_Choose_tuner_refused_on_air", "Large_Choose_tuner_turn_AF_gain", "Large_Choose_tuner_split_pile_up",
    "Large_Choose_tuner_split_transmit", "Large_Choose_AGC_turn_low_cut", "Large_Choose_AGC_on_transmit_turn_low_cut",
    // The block beside the filter, and the filters with the least room for it
    "Large_Signal_history", "Large_Outline_filter_with_notch", "Large_Listening", "Large_Equal_cuts",
    "Large_Last_tx_SSB_receive", "Large_Last_tx_Nothing_sent",

    "Antenna_key_SSB_receive", "Antenna_key_SSB_transmit", "Antenna_key_CW_with_RIT", "Antenna_key_Largest_offsets",
    "Antenna_key_Link_lost", "Antenna_key_Choose_antenna",
    "Antenna_key_Choose_ANT_1_or_2", "Large_Antenna_key_Choose_antenna",

    "Second_always_SSB_receive", "Second_always_SSB_transmit", "Second_always_VFO_B_active", "Second_always_Split_pile_up",
    "Second_always_Memory_channel", "Second_always_Lowest_frequency", "Second_always_Locked", "Second_always_Link_lost",
    "Large_Second_always_SSB_receive", "Second_always_Names_off_SSB_receive", "Second_always_Names_held_SSB_receive",
    "Second_always_Names_held_CW_with_RIT",

    "Names_held_SSB_receive", "Names_held_SSB_transmit", "Names_held_CW_with_RIT", "Names_held_Everything_on",
    "Antenna_key_Names_held_Largest_offsets", "Names_held_Memory_channel", "Names_held_Locked", "Names_held_Refused_on_air",
    "Names_held_Link_lost", "Names_held_Radio_off", "Antenna_key_Names_held_SSB_receive", "Antenna_key_Names_held_Long_names",
    "Names_held_Long_names", "Names_held_Choose_mode", "Large_Names_held_SSB_receive", "Names_off_SSB_receive",
    "Names_off_SSB_transmit", "Names_off_Everything_on", "Antenna_key_Names_off_Largest_offsets", "Names_off_Memory_channel",
    "Names_off_Link_lost", "Names_off_Radio_off", "Names_off_Refused_on_air", "Antenna_key_Names_off_SSB_receive",
    "Names_off_Choose_mode",

    "Large_Names_off_SSB_receive", "Large_Antenna_key_Names_off_Largest_offsets",

    "Large_Touch_key_SSB_receive", "Large_Touch_key_SSB_transmit", "Large_Touch_key_Turn_AF_gain", "Large_Touch_key_Link_lost",
    "Large_Touch_key_Radio_off", "Large_Touch_key_Choose_F_key", "Large_Touch_key_Choose_F_key_refused_when_locked",
    "Large_Touch_key_Choose_F_key_while_asked", "Large_Touch_key_Choose_F_key_without_an_answer",
    "Large_Antenna_key_Touch_key_Choose_F_key_with_long_names", "Large_Antenna_key_Touch_key_Largest_offsets",

    // The received sound below small frequencies
    "Waterfall_SSB_receive", "Waterfall_SSB_transmit", "Waterfall_Split_pile_up", "Waterfall_CW_with_RIT",
    "Waterfall_Everything_on", "Waterfall_Locked", "Waterfall_Refused_on_air", "Waterfall_Memory_channel",
    "Waterfall_Link_lost", "Waterfall_Radio_off", "Waterfall_Names_off_SSB_receive", "Waterfall_Names_held_SSB_receive",
    "Waterfall_Names_held_Everything_on", "Waterfall_Large_SSB_receive", "Waterfall_Choose_mode",
    "Waterfall_Type_a_frequency", "Waterfall_Type_a_frequency_complete",
    // Those with the slim deck. Its line at the longest, and with the other choices
    "Waterfall_Longest_line", "Waterfall_Names_off_Longest_line", "Waterfall_Antenna_key_Names_off_Longest_line",
    "Waterfall_Split_with_RIT", "Waterfall_Names_off_Split_with_RIT", "Waterfall_Antenna_key_SSB_receive",
    "Waterfall_Names_off_Link_lost", "Waterfall_Names_off_Radio_off", "Waterfall_Touch_key_SSB_receive",
    // And with the tall one, which with press + hold is the line all the same
    "Waterfall_tall_SSB_receive", "Waterfall_tall_Split_pile_up", "Waterfall_tall_CW_with_RIT",
    "Waterfall_tall_Everything_on", "Waterfall_tall_Memory_channel", "Waterfall_tall_Link_lost",
    "Waterfall_tall_Radio_off",
    "Waterfall_tall_Names_off_SSB_receive", "Waterfall_tall_Names_held_SSB_receive", "Waterfall_tall_Choose_mode",

    // The frequencies in the top panel, above a higher sound. First beside three meters
    "Waterfall_top_SSB_receive", "Waterfall_top_Split_pile_up", "Waterfall_top_Second_always_SSB_receive",
    "Waterfall_top_SSB_transmit", "Waterfall_top_CW_with_RIT", "Waterfall_top_CW_transmit", "Waterfall_top_Transmit_with_PROC",
    "Waterfall_top_Split_transmit", "Waterfall_top_High_SWR", "Waterfall_top_Everything_on", "Waterfall_top_Largest_offsets",
    "Waterfall_top_Memory_channel", "Waterfall_top_Locked", "Waterfall_top_Refused_when_locked", "Waterfall_top_Refused_on_air",
    "Waterfall_top_Type_a_frequency", "Waterfall_top_Type_a_frequency_complete", "Waterfall_top_Turn_AF_gain",
    "Waterfall_top_Turn_RIT", "Waterfall_top_Turn_DATA", "Waterfall_top_PROC_level_on_transmit",
    "Waterfall_top_Turn_RF_power_at_high_SWR", "Waterfall_top_Nine_digits", "Waterfall_top_Second_always_Nine_digits",
    "Waterfall_top_Nine_digits_locked", "Waterfall_top_Link_lost", "Waterfall_top_Radio_off", "Waterfall_top_Names_off_SSB_receive",
    "Waterfall_top_Names_held_SSB_receive", "Waterfall_top_Names_held_Everything_on", "Waterfall_top_Choose_mode",
    "Waterfall_top_Turn_low_cut", "Waterfall_top_Longest_line", "Waterfall_top_Antenna_key_SSB_receive",
    "Waterfall_top_Names_off_SSB_transmit", "Waterfall_top_Names_off_Longest_line", "Waterfall_top_Names_off_Split_with_RIT",
    "Waterfall_top_Antenna_key_Names_off_Longest_line", "Waterfall_top_Names_off_Link_lost",
    "Waterfall_top_Names_off_Radio_off", "Waterfall_top_Names_off_Choose_mode",
    // And beside one large meter
    "Waterfall_top_Large_SSB_receive", "Waterfall_top_Large_Split_pile_up", "Waterfall_top_Large_Second_always_SSB_receive",
    "Waterfall_top_Large_SSB_transmit", "Waterfall_top_Large_CW_with_RIT", "Waterfall_top_Large_CW_transmit",
    "Waterfall_top_Large_Transmit_with_PROC", "Waterfall_top_Large_Split_transmit", "Waterfall_top_Large_High_SWR",
    "Waterfall_top_Large_Everything_on", "Waterfall_top_Large_Memory_channel", "Waterfall_top_Large_Locked",
    "Waterfall_top_Large_Refused_when_locked", "Waterfall_top_Large_Refused_on_air", "Waterfall_top_Large_Type_a_frequency",
    "Waterfall_top_Large_Turn_AF_gain", "Waterfall_top_Large_Turn_RIT", "Waterfall_top_Large_Turn_DATA",
    "Waterfall_top_Large_PROC_level_on_transmit", "Waterfall_top_Large_Turn_PROC_output_on_transmit",
    "Waterfall_top_Large_Turn_RIT_on_transmit", "Waterfall_top_Large_Turn_CW_speed_on_transmit",
    "Waterfall_top_Large_Nine_digits", "Waterfall_top_Large_Second_always_Nine_digits",
    "Waterfall_top_Large_Nine_digits_locked", "Waterfall_top_Large_Link_lost", "Waterfall_top_Large_Radio_off",
    "Waterfall_top_Large_Names_off_SSB_receive", "Waterfall_top_Large_Names_held_SSB_receive",
    "Waterfall_top_Large_Choose_tuner", "Waterfall_top_Large_Turn_low_cut", "Waterfall_top_Large_Names_off_Longest_line",
    "Waterfall_top_Large_Antenna_key_Names_off_Longest_line", "Waterfall_top_Large_Names_off_Split_with_RIT",
    "Waterfall_top_Large_Touch_key_SSB_receive", "Waterfall_top_Large_Touch_key_Choose_F_key",
    // The strip of the picture, which a hold on it opens
    "Waterfall_Choose_waterfall", "Waterfall_Large_Choose_waterfall", "Waterfall_top_Choose_waterfall",
    "Waterfall_top_Large_Choose_waterfall", "Waterfall_Choose_waterfall_changed", "Waterfall_top_Choose_waterfall_changed",
    "Waterfall_Choose_waterfall_marked", "Waterfall_tall_Choose_waterfall",
};

constexpr const char *kMessages[][2] = {
    {"Refused_when_locked", "LOCKED"},
    {"Refused_on_air", "ON AIR"},
    {"Refused_without_link", "NO ARCI"},
    {"Choose_tuner_refused_when_locked", "LOCKED"},
    {"Choose_mode_refused_when_locked", "LOCKED"},
    {"Choose_band_refused_on_air", "ON AIR"},
    {"Choose_F_key_refused_when_locked", "LOCKED"},
    {"Type_a_frequency_not_valid", "OUT OF RANGE"},
    {"Choose_tuner_refused_on_air", "ON AIR"},
};

struct ChoiceName {
    const char *before;  // The name of the state
    void (*choose)(MainScreenChoices &);
};
constexpr ChoiceName kChoices[] = {
    // Not Waterfall_large_: beside Waterfall_Large_ that would be the same file name on Windows
    {"Waterfall_top_", [](MainScreenChoices &c) { c.waterfall = ui::Waterfall::Large; }},
    // Before Waterfall_, which it begins with
    {"Waterfall_tall_", [](MainScreenChoices &c) {
         c.waterfall = ui::Waterfall::Small;
         c.deck_size = ui::DeckSize::Tall;
     }},
    {"Waterfall_", [](MainScreenChoices &c) { c.waterfall = ui::Waterfall::Small; }},
    {"Large_", [](MainScreenChoices &c) { c.meters_at_top = ui::MetersAtTop::OneLarge; }},
    {"Last_tx_", [](MainScreenChoices &c) { c.beside_filter = ui::BesideFilter::LastTx; }},
    {"Antenna_key_", [](MainScreenChoices &c) { c.antenna_touch = ui::AntennaTouch::TouchKey; }},
    {"Second_always_", [](MainScreenChoices &c) { c.second_vfo_shown = ui::SecondVfoShown::Always; }},
    {"Names_off_", [](MainScreenChoices &c) { c.key_names_shown = ui::KeyNamesShown::Off; }},
    {"Names_held_", [](MainScreenChoices &c) { c.key_names_shown = ui::KeyNamesShown::PressAndHold; }},
    {"Touch_key_", [](MainScreenChoices &c) { c.key_names_shown = ui::KeyNamesShown::TouchKey; }},
};

const char *read_choices(const char *state, MainScreenChoices &choices) {
    for (const ChoiceName &one : kChoices) {
        const size_t length = std::strlen(one.before);
        if (std::strncmp(state, one.before, length) != 0) continue;
        one.choose(choices);
        state += length;
    }
    return state;
}

}  // namespace

MainScreenChoices choices_of(const char *state) {
    MainScreenChoices choices;
    read_choices(state, choices);
    return choices;
}

const char *without_choices(const char *state) {
    MainScreenChoices choices;
    return read_choices(state, choices);
}

const std::span<const char *const> kMainScreenStates = kStates;

MainScreenState main_screen_state(const char *state) {
    const MainScreenChoices choices = choices_of(state);
    state = without_choices(state);
    MainScreenState result = {.key_names_shown = choices.key_names_shown,
                              .waterfall = choices.waterfall,
                              .deck_size = choices.deck_size,
                              .top = top_panel_state(state),
                              .field = field_state(state),
                              .functions = function_row_state(state),
                              .bottom = bottom_row_state(state),
                              .key_names = key_names_state(state),
                              .strip = strip_state(state),
                              .large_filter = large_filter_state(state),
                              .sound = sound_strip_state(state)};
    result.top.meters_at_top = choices.meters_at_top;
    result.top.beside.kind = choices.beside_filter;
    result.top.macros_key = choices.key_names_shown == ui::KeyNamesShown::TouchKey;
    result.bottom.antenna_touch = choices.antenna_touch;
    result.field.shifts = result.bottom.shifts;
    result.field.second_shown &= choices.second_vfo_shown == ui::SecondVfoShown::Always || result.field.shifts.split.value_or(false);
    if (choices.antenna_touch == ui::AntennaTouch::TouchKey &&
        !ui::has_bottom_line(choices.key_names_shown, choices.waterfall, choices.deck_size) &&
        std::strcmp(result.bottom.antenna, "2") == 0) {
        result.bottom.antenna = "ANT 2";
    }
    return result;
}

void show_main_screen(ui::MainScreen &screen, const MainScreenState &state) {
    screen.arrange(state.key_names_shown, state.waterfall, state.top.meters_at_top, state.deck_size);
    screen.show_top(state.top);
    screen.show_field(state.field);
    screen.show_functions(state.functions);
    screen.show_bottom(state.bottom);
    screen.show_key_names(state.key_names);
    screen.show_strip(state.strip);
    screen.show_large_filter(state.large_filter);
    screen.show_sound_strip(state.sound);
}

void show_main_screen(ui::MainScreen &screen, const char *state) {
    show_main_screen(screen, main_screen_state(state));
    state = without_choices(state);
    const char *text = "";
    for (const auto &message : kMessages) {
        if (std::strcmp(message[0], state) == 0) text = message[1];
    }
    screen.show_message(text);
}

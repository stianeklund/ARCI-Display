/**
 * @file radio_subjects.cpp
 * @brief LVGL 9 Subject definitions and initialization for radio state
 *
 * All subjects are statically allocated to avoid heap fragmentation.
 * POINTER-type subjects use static buffers for their payloads.
 */

#include "radio_subjects.h"
#include "esp_log.h"
#include "ui/main_screen/main_screen_choices.h"
#include <string.h>

static const char *TAG = "RADIO_SUBJECTS";

static bool s_initialized = false;

// ============================================================================
// Static Buffers for POINTER Subjects
// ============================================================================

static radio::RadioEvent s_event_buffer;
static radio::VfoState s_vfo_buffer;
static kenwood_if_data_t s_if_data_buffer = {0};
static transverter_state_t s_transverter_state_buffer = {0};
static transverter_xo_data_t s_xo_buffer = {0};
static transverter_ex056_data_t s_ex056_buffer = {0};
static antenna_system_state_t s_antenna_state_buffer = {0};
static memory_channel_data_t s_memory_channel_buffer = {0};

// ============================================================================
// Subject Definitions - TX State
// ============================================================================

lv_subject_t radio_event_subject;
lv_subject_t radio_tx_status_subject;
lv_subject_t radio_rit_status_subject;
lv_subject_t radio_xit_status_subject;

// ============================================================================
// Subject Definitions - Radio Configuration
// ============================================================================

lv_subject_t radio_mode_subject;
lv_subject_t radio_data_mode_subject;
lv_subject_t radio_vox_subject;
lv_subject_t radio_agc_subject;
lv_subject_t radio_preamp_subject;
lv_subject_t radio_att_subject;
lv_subject_t radio_nb_subject;
lv_subject_t radio_nr_subject;
lv_subject_t radio_notch_subject;
lv_subject_t radio_notch_freq_subject;
lv_subject_t radio_proc_subject;
lv_subject_t radio_at_status_subject;
lv_subject_t radio_af_gain_subject;
lv_subject_t radio_rf_gain_subject;
lv_subject_t radio_lock_subject;
lv_subject_t radio_filter_subject;

// ============================================================================
// Subject Definitions - VFO/Frequency
// ============================================================================

lv_subject_t radio_vfo_consolidated_subject;

// ============================================================================
// Subject Definitions - IF Data
// ============================================================================

lv_subject_t radio_if_data_subject;
lv_subject_t radio_memory_channel_subject;

// ============================================================================
// Subject Definitions - Filter
// ============================================================================

lv_subject_t radio_sh_filter_subject;
lv_subject_t radio_sl_filter_subject;
lv_subject_t radio_cw_bandwidth_subject;
lv_subject_t radio_cw_shift_hz_subject;
lv_subject_t radio_ssb_filter_mode_subject;
lv_subject_t radio_ssb_data_filter_mode_subject;

// ============================================================================
// Subject Definitions - CW Menu
// ============================================================================

lv_subject_t radio_cw_sidetone_volume_subject;
lv_subject_t radio_cw_pitch_hz_subject;
lv_subject_t radio_cw_speed_subject;
lv_subject_t radio_fm_mic_gain_subject;
lv_subject_t radio_usb_input_level_subject;
lv_subject_t radio_usb_output_level_subject;
lv_subject_t radio_acc2_input_level_subject;
lv_subject_t radio_acc2_output_level_subject;

// ============================================================================
// Subject Definitions - Transverter
// ============================================================================

lv_subject_t radio_transverter_state_subject;
lv_subject_t radio_transverter_xo_subject;
lv_subject_t radio_transverter_ex056_subject;

// ============================================================================
// Subject Definitions - Antenna
// ============================================================================

lv_subject_t radio_antenna_state_subject;
lv_subject_t radio_antenna_not_switched_subject;
lv_subject_t radio_antenna_select_subject;

// ============================================================================
// Subject Definitions - UI Settings
// ============================================================================

lv_subject_t radio_peak_hold_enabled_subject;
lv_subject_t radio_pep_enabled_subject;
lv_subject_t radio_peak_hold_duration_subject;
lv_subject_t radio_smeter_averaging_subject;
lv_subject_t radio_backlight_subject;
lv_subject_t radio_solid_filter_graph_subject;
lv_subject_t radio_second_vfo_shown_subject;
lv_subject_t radio_meters_at_top_subject;
lv_subject_t radio_beside_filter_subject;
lv_subject_t radio_antenna_touch_subject;
lv_subject_t radio_key_names_shown_subject;
lv_subject_t radio_waterfall_subject;
lv_subject_t radio_deck_size_subject;
lv_subject_t radio_tx_wave_subject;
lv_subject_t radio_sound_gain_subject;
lv_subject_t radio_sound_contrast_subject;
lv_subject_t radio_sound_averaging_subject;
lv_subject_t radio_sound_flatten_subject;
lv_subject_t radio_sound_speed_subject;
lv_subject_t radio_sound_colors_subject;
lv_subject_t radio_sound_cleaning_subject;
lv_subject_t radio_listen_speaker_subject;
lv_subject_t radio_listen_usb_subject;
lv_subject_t radio_transverter_enabled_subject;
lv_subject_t radio_auto_filter_b_split_cw_subject;
lv_subject_t radio_updates_from_arci_subject;

// ============================================================================
// Initialization
// ============================================================================

esp_err_t radio_subjects_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "Radio subjects already initialized");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing radio subjects");

    // TX state subjects (INT as bool)
    lv_subject_init_pointer(&radio_event_subject, &s_event_buffer);
    lv_subject_init_int(&radio_tx_status_subject, 0);
    // -1 where 0 is a real answer: observers only hear a change, and a tap must not change what is not known
    lv_subject_init_int(&radio_rit_status_subject, -1);
    lv_subject_init_int(&radio_xit_status_subject, -1);

    // Radio configuration subjects
    lv_subject_init_int(&radio_mode_subject, 0);
    lv_subject_init_int(&radio_data_mode_subject, -1);
    lv_subject_init_int(&radio_vox_subject, -1);
    lv_subject_init_int(&radio_agc_subject, -1);
    lv_subject_init_int(&radio_preamp_subject, -1);
    lv_subject_init_int(&radio_att_subject, -1);
    lv_subject_init_int(&radio_nb_subject, -1);
    lv_subject_init_int(&radio_nr_subject, -1);
    lv_subject_init_int(&radio_notch_subject, -1);
    lv_subject_init_int(&radio_notch_freq_subject, -1);
    lv_subject_init_int(&radio_proc_subject, -1);
    lv_subject_init_int(&radio_at_status_subject, -1);
    lv_subject_init_int(&radio_af_gain_subject, -1);
    lv_subject_init_int(&radio_rf_gain_subject, -1);
    lv_subject_init_int(&radio_lock_subject, 0);
    lv_subject_init_int(&radio_filter_subject, 0);

    // VFO/Frequency subjects
    lv_subject_init_pointer(&radio_vfo_consolidated_subject, &s_vfo_buffer);

    // IF data subjects (POINTER)
    lv_subject_init_pointer(&radio_if_data_subject, &s_if_data_buffer);
    lv_subject_init_pointer(&radio_memory_channel_subject, &s_memory_channel_buffer);

    // Filter subjects
    lv_subject_init_int(&radio_sh_filter_subject, -1);
    lv_subject_init_int(&radio_sl_filter_subject, -1);
    lv_subject_init_int(&radio_cw_bandwidth_subject, 0);
    lv_subject_init_int(&radio_cw_shift_hz_subject, 0);
    lv_subject_init_int(&radio_ssb_filter_mode_subject, 0);
    lv_subject_init_int(&radio_ssb_data_filter_mode_subject, 0);

    // The menu of the radio. -1 until it has answered
    lv_subject_init_int(&radio_cw_sidetone_volume_subject, -1);
    lv_subject_init_int(&radio_cw_pitch_hz_subject, -1);
    lv_subject_init_int(&radio_cw_speed_subject, -1);
    lv_subject_init_int(&radio_fm_mic_gain_subject, -1);
    lv_subject_init_int(&radio_usb_input_level_subject, -1);
    lv_subject_init_int(&radio_usb_output_level_subject, -1);
    lv_subject_init_int(&radio_acc2_input_level_subject, -1);
    lv_subject_init_int(&radio_acc2_output_level_subject, -1);

    // Transverter subjects (POINTER)
    lv_subject_init_pointer(&radio_transverter_state_subject, &s_transverter_state_buffer);
    lv_subject_init_pointer(&radio_transverter_xo_subject, &s_xo_buffer);
    lv_subject_init_pointer(&radio_transverter_ex056_subject, &s_ex056_buffer);

    // Antenna subjects
    lv_subject_init_pointer(&radio_antenna_state_subject, &s_antenna_state_buffer);
    lv_subject_init_int(&radio_antenna_not_switched_subject, 0);
    lv_subject_init_int(&radio_antenna_select_subject, -1);

    // UI settings subjects
    lv_subject_init_int(&radio_peak_hold_enabled_subject, 0);
    lv_subject_init_int(&radio_pep_enabled_subject, 1);
    lv_subject_init_int(&radio_peak_hold_duration_subject, 100);  // 100ms default (matches DEFAULT_PEAK_HOLD_DURATION)
    lv_subject_init_int(&radio_smeter_averaging_subject, 0);
    lv_subject_init_int(&radio_backlight_subject, 255);  // Full brightness
    lv_subject_init_int(&radio_solid_filter_graph_subject, 1);
    lv_subject_init_int(&radio_second_vfo_shown_subject, static_cast<int32_t>(ui::SecondVfoShown::InSplit));
    lv_subject_init_int(&radio_meters_at_top_subject, static_cast<int32_t>(ui::MetersAtTop::Three));
    lv_subject_init_int(&radio_beside_filter_subject, static_cast<int32_t>(ui::BesideFilter::Signal));
    lv_subject_init_int(&radio_antenna_touch_subject, static_cast<int32_t>(ui::AntennaTouch::ShowOnly));
    lv_subject_init_int(&radio_key_names_shown_subject, static_cast<int32_t>(ui::KeyNamesShown::Press));
    lv_subject_init_int(&radio_waterfall_subject, 0);
    lv_subject_init_int(&radio_deck_size_subject, static_cast<int32_t>(ui::DeckSize::Slim));
    lv_subject_init_int(&radio_tx_wave_subject, 0);
    lv_subject_init_int(&radio_sound_gain_subject, 0);
    lv_subject_init_int(&radio_sound_contrast_subject, ui::kSoundContrastDefault);
    lv_subject_init_int(&radio_sound_averaging_subject, 0);
    lv_subject_init_int(&radio_sound_flatten_subject, 2);
    lv_subject_init_int(&radio_sound_speed_subject, 0);
    lv_subject_init_int(&radio_sound_colors_subject, 0);
    lv_subject_init_int(&radio_sound_cleaning_subject, 0);
    lv_subject_init_int(&radio_listen_speaker_subject, static_cast<int32_t>(ui::ListenSound::Filtered));
    lv_subject_init_int(&radio_listen_usb_subject, static_cast<int32_t>(ui::ListenSound::Wide));
    lv_subject_init_int(&radio_transverter_enabled_subject, -1);
    lv_subject_init_int(&radio_auto_filter_b_split_cw_subject, 0);  // OFF by default
    lv_subject_init_int(&radio_updates_from_arci_subject, -1);

    s_initialized = true;
    ESP_LOGI(TAG, "Radio subjects initialized successfully");
    return ESP_OK;
}

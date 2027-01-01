/**
 * @file radio_subjects.h
 * @brief LVGL 9 Subject declarations for radio state management
 *
 * This module provides statically allocated lv_subject_t instances for all
 * radio parameters. Subjects provide reactive data binding - UI observers
 * are automatically notified when values change.
 *
 * Thread Safety:
 *   Subjects must only be modified from the LVGL task context.
 *   Use radio_subject_updater.h functions for cross-task updates.
 */
#ifndef RADIO_SUBJECTS_H
#define RADIO_SUBJECTS_H

#include "lvgl.h"
#include "cat_parser.h"
#include "cat_shared_types.h"
#include "antenna_control.h"
#include "radio_event.h"
#include "vfo_view.h"

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// TX State Subjects (boolean as INT, 0/1)
// ============================================================================

/** Transmit, tuner and meter messages in the order they came in (pointer to radio::RadioEvent) */
extern lv_subject_t radio_event_subject;

/** Transmit status (0=RX, 1=TX). Written by RadioModel only */
extern lv_subject_t radio_tx_status_subject;

/** RIT status (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_rit_status_subject;

/** XIT status (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_xit_status_subject;

// ============================================================================
// Radio Configuration Subjects (INT type)
// ============================================================================

/** Operating mode (0-9, maps to mode enum) */
extern lv_subject_t radio_mode_subject;

/** Data mode status (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_data_mode_subject;

/** VOX status (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_vox_subject;

/** AGC mode (0=OFF, 1=SLOW, 2=FAST, -1=not known yet) */
extern lv_subject_t radio_agc_subject;

/** Preamp level (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_preamp_subject;

/** Attenuator (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_att_subject;

/** NB mode (0=OFF, 1=NB1, 2=NB2, 3=NB3, -1=not known yet) */
extern lv_subject_t radio_nb_subject;

/** NR mode (0=OFF, 1=NR1, 2=NR2, -1=not known yet) */
extern lv_subject_t radio_nr_subject;

/** Notch mode (0=OFF, 1=AUTO, 2=MANUAL, 3=MANUAL_WIDE, -1=not known yet) */
extern lv_subject_t radio_notch_subject;

/** Manual notch position (BP, 0-127, no published Hz mapping), -1 until reported */
extern lv_subject_t radio_notch_freq_subject;

/** Processor status (0=OFF, 1=ON, -1=not known yet) */
extern lv_subject_t radio_proc_subject;

/** Auto tuner (bit 0: in the receive path, bit 1: in the transmit path, bit 2: tuning), -1 until reported */
extern lv_subject_t radio_at_status_subject;

/** AF gain level (0-255). -1: not known yet */
extern lv_subject_t radio_af_gain_subject;

/** RF gain level (0-255). -1: not known yet */
extern lv_subject_t radio_rf_gain_subject;

/** Panel lock of ARCI (LK, 0=OFF, 1=ON) */
extern lv_subject_t radio_lock_subject;

/** IF filter (FL, 1=A, 2=B), 0 until reported */
extern lv_subject_t radio_filter_subject;

// ============================================================================
// VFO/Frequency Subjects (POINTER to static buffers)
// ============================================================================

/** Frequencies and roles of the VFOs (pointer to radio::VfoState) */
extern lv_subject_t radio_vfo_consolidated_subject;

// ============================================================================
// IF Data Subjects (POINTER to static buffers)
// ============================================================================

/** IF command data (pointer to kenwood_if_data_t) */
extern lv_subject_t radio_if_data_subject;

/** Memory channel data (pointer to memory_channel_data_t) */
extern lv_subject_t radio_memory_channel_subject;

// ============================================================================
// Filter Subjects
// ============================================================================

/** SH (High cut or shift) filter index, -1 until reported */
extern lv_subject_t radio_sh_filter_subject;

/** SL (Low cut or width) filter index, -1 until reported */
extern lv_subject_t radio_sl_filter_subject;

/** CW and FSK bandwidth (Hz), 0 until reported */
extern lv_subject_t radio_cw_bandwidth_subject;

/** CW filter center as sent by IS (Hz), 0 until reported */
extern lv_subject_t radio_cw_shift_hz_subject;

/** SSB filter mode (0=Hi/Lo, 1=Width/Shift) */
extern lv_subject_t radio_ssb_filter_mode_subject;

/** SSB-DATA filter mode (0=Hi/Lo, 1=Width/Shift) */
extern lv_subject_t radio_ssb_data_filter_mode_subject;

// ============================================================================
// CW Menu Subjects
// ============================================================================

// The menu of the radio and its keying speed. -1 until the radio has answered

/** CW sidetone volume (0=OFF, 1-20) */
extern lv_subject_t radio_cw_sidetone_volume_subject;

/** CW TX pitch / sidetone frequency (Hz) */
extern lv_subject_t radio_cw_pitch_hz_subject;

/** CW keying speed (KS, WPM). Only a build with the client of a radio unit asks for it and reads the answers */
extern lv_subject_t radio_cw_speed_subject;

/** FM mic gain (1-3) */
extern lv_subject_t radio_fm_mic_gain_subject;

/** USB audio input level (0-9) */
extern lv_subject_t radio_usb_input_level_subject;

/** USB audio output level (0-9) */
extern lv_subject_t radio_usb_output_level_subject;

/** ACC2 AF input level (0-9) */
extern lv_subject_t radio_acc2_input_level_subject;

/** ACC2 AF output level (0-9) */
extern lv_subject_t radio_acc2_output_level_subject;

// ============================================================================
// Transverter Subjects (POINTER to static buffers)
// ============================================================================

/** Transverter state (pointer to transverter_state_t) */
extern lv_subject_t radio_transverter_state_subject;

/** Transverter XO data (pointer to transverter_xo_data_t) */
extern lv_subject_t radio_transverter_xo_subject;

/** Transverter EX056 data (pointer to transverter_ex056_data_t) */
extern lv_subject_t radio_transverter_ex056_subject;

// ============================================================================
// Antenna Subjects (POINTER to static buffers)
// ============================================================================

/** Antenna system state with the names (pointer to antenna_system_state_t) */
extern lv_subject_t radio_antenna_state_subject;

/** Another number each time an antenna that was asked for is not sent to the server. 0: never yet */
extern lv_subject_t radio_antenna_not_switched_subject;

/** Antenna of the radio (0=ANT 1, 1=ANT 2), -1 until reported */
extern lv_subject_t radio_antenna_select_subject;

// ============================================================================
// UI Settings Subjects
// ============================================================================

/** Peak hold enabled (0=OFF, 1=ON) */
extern lv_subject_t radio_peak_hold_enabled_subject;

/** Peak mark shows the highest power sample on transmit (0=OFF, 1=ON) */
extern lv_subject_t radio_pep_enabled_subject;

/** Peak hold duration (ms) */
extern lv_subject_t radio_peak_hold_duration_subject;

/** S-meter averaging enabled (0=OFF, 1=ON) */
extern lv_subject_t radio_smeter_averaging_subject;

/** Backlight level now (0-255, 0=dark). Everything that changes the light sets it */
extern lv_subject_t radio_backlight_subject;

/** Filter graph style (0=outlined and tinted, 1=solid) */
extern lv_subject_t radio_solid_filter_graph_subject;

/** When the other VFO stands below the main frequency (ui::SecondVfoShown) */
extern lv_subject_t radio_second_vfo_shown_subject;

/** What the left half of the top panel shows (ui::MetersAtTop) */
extern lv_subject_t radio_meters_at_top_subject;

/** What stands beside the filter with one large meter (ui::BesideFilter) */
extern lv_subject_t radio_beside_filter_subject;

/** Whether the antenna on the main screen can be touched (ui::AntennaTouch) */
extern lv_subject_t radio_antenna_touch_subject;

/** Which macro names stand above the F-keys (ui::KeyNamesShown) */
extern lv_subject_t radio_key_names_shown_subject;

/** The received sound as curve and waterfall below the frequencies (ui::Waterfall: 0=OFF, 1=SMALL, 2=LARGE) */
extern lv_subject_t radio_waterfall_subject;

/** The settings below the small waterfall on one line or two (ui::DeckSize: 0=SLIM, 1=TALL) */
extern lv_subject_t radio_deck_size_subject;

/** On transmit the waveform of the sent sound in the place of the spectrum's curve (0=OFF, 1=ON) */
extern lv_subject_t radio_tx_wave_subject;

/** Of the picture of the sound: the black level in dB, -12 to +12 */
extern lv_subject_t radio_sound_gain_subject;

/** 0 to 10: how narrow the range from black to white is, 5 as it comes */
extern lv_subject_t radio_sound_contrast_subject;

/** How long the lines are averaged (ui::SoundAveraging: 0=OFF, 3=HIGH) */
extern lv_subject_t radio_sound_averaging_subject;

/** The slope of the received noise taken out (ui::SoundFlatten: 0=OFF, 1=ON, 2=AUTO, in the DATA modes) */
extern lv_subject_t radio_sound_flatten_subject;

/** How fast the waterfall runs (ui::SoundSpeed: 0=FAST, 1=SLOW, 2=LONG, 3=RAPID) */
extern lv_subject_t radio_sound_speed_subject;

/** The colors of the waterfall (ui::SoundColors: 0=BLUE, 1=CLASSIC) */
extern lv_subject_t radio_sound_colors_subject;
extern lv_subject_t radio_sound_cleaning_subject;

/** Where the listening filter is heard, in the speaker and over USB (ui::ListenSound: 0=FILTERED, 1=WIDE) */
extern lv_subject_t radio_listen_speaker_subject;
extern lv_subject_t radio_listen_usb_subject;

/** Transverter enabled (UIXD) toggle (0=OFF, 1=ON, -1 until ARCI has told it) */
extern lv_subject_t radio_transverter_enabled_subject;

/** Auto IF filter B on split+CW (UIFF) toggle (0=OFF, 1=ON) */
extern lv_subject_t radio_auto_filter_b_split_cw_subject;

/** Updates from ARCI (UIDE) (0=OFF: ARCI only answers UIDE;, 1=ON, -1 until ARCI has told it) */
extern lv_subject_t radio_updates_from_arci_subject;

// ============================================================================
// Initialization
// ============================================================================

/**
 * @brief Initialize all radio subjects
 *
 * Must be called from LVGL task context after lv_init() and before
 * any UI code that references subjects.
 *
 * @return ESP_OK on success
 */
esp_err_t radio_subjects_init(void);

#ifdef __cplusplus
}
#endif

#endif // RADIO_SUBJECTS_H

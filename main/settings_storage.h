#pragma once

#include "esp_err.h"
#include "cat_polling.h"
#include "screensaver.h"
#include "radio/listening_filter.h"
#include "ui/main_screen/main_screen_choices.h"

#ifdef __cplusplus
extern "C" {
#endif

// Settings storage keys
#define NVS_NAMESPACE "rrd_settings"
#define KEY_XVTR_OFFSET_MIX "xvtr_mix"
#define KEY_CAT_POLLING "cat_polling"
#define KEY_AI_MODE "ai_mode"
#define KEY_PEAK_HOLD "peak_hold"
#define KEY_PEAK_HOLD_DURATION "peak_duration"
#define KEY_PEP_ENABLED "pep_enabled"
#define KEY_SMETER_AVERAGING "smeter_avg"
#define KEY_ANTENNA_SWITCH "ant_switch"
#define KEY_WAKE_ON_TX "wake_on_tx"
#define KEY_AUTO_FILTER_B_SPLIT_CW "auto_filt_b_cw"
#define KEY_SOLID_FILTER_GRAPH "solid_filter"
#define KEY_SECOND_VFO_SHOWN "second_vfo"
#define KEY_METERS_AT_TOP "meters_at_top"
#define KEY_BESIDE_FILTER "beside_filter"
#define KEY_ANTENNA_TOUCH "antenna_touch"
#define KEY_KEY_NAMES_SHOWN "key_names"
#define KEY_WATERFALL "waterfall"
#define KEY_DECK_SIZE "deck_size"
#define KEY_TX_WAVE "tx_wave"
#define KEY_SOUND_GAIN "sound_gain"  // Saved with 12 added, so that it is not below 0
#define KEY_SOUND_CONTRAST "sound_contrast"
#define KEY_SOUND_AVERAGING "sound_avg"
#define KEY_SOUND_FLATTEN "sound_flatten"
#define KEY_SOUND_SPEED "sound_speed"
#define KEY_SOUND_COLORS "sound_colors"
#define KEY_SOUND_CLEANING "sound_clean"
#define KEY_BRIGHTNESS "brightness"
#define KEY_SCREENSAVER_TIMEOUT "saver_timeout"
#define KEY_LISTENING "listening"
#define KEY_LISTEN_SPEAKER "listen_speaker"
#define KEY_LISTEN_USB "listen_usb"
#define KEY_LISTEN_VIEW "listen_view"

// Settings structure for easy access
typedef struct {
    bool xvtr_offset_mix_enabled;
    bool cat_polling_enabled;
    cat_ai_mode_t ai_mode;
    bool peak_hold_enabled;
    uint32_t peak_hold_duration_ms;
    bool pep_enabled;
    bool smeter_averaging_enabled;
    bool antenna_switch_enabled;
    bool wake_on_tx_enabled;
    bool auto_filter_b_split_cw_enabled;
    bool solid_filter_graph_enabled;
    ui::SecondVfoShown second_vfo_shown;
    ui::MetersAtTop meters_at_top;
    ui::BesideFilter beside_filter;
    ui::AntennaTouch antenna_touch;
    ui::KeyNamesShown key_names_shown;
    ui::DeckSize deck_size;   // Only counts with Waterfall SMALL, so only in a build with the client
    ui::Waterfall waterfall;  // Only a build with the client shows it
    bool tx_wave_enabled;    // The same
    int8_t sound_gain_db;    // Of the picture of the sound, these six
    uint8_t sound_contrast;
    ui::SoundAveraging sound_averaging;
    ui::SoundFlatten sound_flatten;
    ui::SoundSpeed sound_speed;
    ui::SoundColors sound_colors;
    ui::SoundCleaning sound_cleaning;
    uint8_t brightness;                       // 1-255
    screensaver_timeout_t screensaver_timeout;
    radio::ListeningState listening;          // Only a build with the client changes it
    ui::ListenSound listen_speaker;           // The same, these three
    ui::ListenSound listen_usb;
    ui::ListenView listen_view;
} user_settings_t;

// Default settings values
#define DEFAULT_XVTR_OFFSET_MIX false
#define DEFAULT_CAT_POLLING false
#define DEFAULT_AI_MODE AI_MODE_UNKNOWN
#define DEFAULT_PEAK_HOLD false
#define DEFAULT_PEAK_HOLD_DURATION 100
#define DEFAULT_PEP_ENABLED true
#define DEFAULT_SMETER_AVERAGING true
#define DEFAULT_ANTENNA_SWITCH false
#define DEFAULT_WAKE_ON_TX true
#define DEFAULT_AUTO_FILTER_B_SPLIT_CW false
#define DEFAULT_SOLID_FILTER_GRAPH true
#define DEFAULT_SECOND_VFO_SHOWN ui::SecondVfoShown::InSplit
#define DEFAULT_METERS_AT_TOP ui::MetersAtTop::Three
#define DEFAULT_BESIDE_FILTER ui::BesideFilter::Signal
#define DEFAULT_ANTENNA_TOUCH ui::AntennaTouch::ShowOnly
#define DEFAULT_KEY_NAMES_SHOWN ui::KeyNamesShown::Press
#define DEFAULT_WATERFALL ui::Waterfall::Off
#define DEFAULT_DECK_SIZE ui::DeckSize::Slim
#define DEFAULT_TX_WAVE false
#define DEFAULT_SOUND_GAIN 0
#define DEFAULT_SOUND_CONTRAST ui::kSoundContrastDefault
#define DEFAULT_SOUND_AVERAGING ui::SoundAveraging::Off
#define DEFAULT_SOUND_FLATTEN ui::SoundFlatten::Auto
#define DEFAULT_SOUND_SPEED ui::SoundSpeed::Fast
#define DEFAULT_SOUND_CLEANING ui::SoundCleaning::Off
#define DEFAULT_SOUND_COLORS ui::SoundColors::Blue
#define DEFAULT_LISTEN_SPEAKER ui::ListenSound::Filtered
#define DEFAULT_LISTEN_USB ui::ListenSound::Wide  // Programs for digital modes need all of it
#define DEFAULT_LISTEN_VIEW ui::ListenView::Wide
#define DEFAULT_BRIGHTNESS 200
#define DEFAULT_SCREENSAVER_TIMEOUT SCREENSAVER_15_MIN

/**
 * Initialize settings storage and the task behind settings_request_save()
 * Must be called after nvs_flash_init()
 * @return ESP_OK on success
 */
esp_err_t settings_storage_init(void);

/**
 * Load all settings from NVS
 * @param settings Pointer to settings structure to populate
 * @return ESP_OK on success
 */
esp_err_t settings_load(user_settings_t *settings);

/**
 * Save all settings to NVS now. Blocks while flash is written; values that have not
 * changed are not written again.
 * @param settings Pointer to settings structure to save
 * @return ESP_OK on success
 */
esp_err_t settings_save(const user_settings_t *settings);

/**
 * Save all settings in the background, once no further change has arrived for a second.
 * Returns at once, so it is safe to call from UI event handlers. LVGL task only.
 * @param settings Pointer to settings structure, copied before returning
 * @return ESP_OK if the save was scheduled
 */
esp_err_t settings_request_save(const user_settings_t *settings);

/**
 * Whether a save asked for by settings_request_save() has not been tried yet. LVGL task only.
 */
bool settings_save_pending(void);

#ifdef __cplusplus
}
#endif

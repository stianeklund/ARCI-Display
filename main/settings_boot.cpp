#include "settings_boot.h"

#include "antenna_link.h"
#include "cat_polling.h"
#include "cat_state.hpp"
#include "esp_log.h"
#include "lvgl.h"
#include "radio/radio_subjects.h"
#include "remote/remote_client.h"
#include "remote_built.h"
#include "screensaver.h"

static const char *TAG = "SETTINGS_BOOT";

static constexpr uint32_t AI_MODE_DELAY_MS = 100;

// The defaults stay when loading fails
static user_settings_t s_settings = {
    .xvtr_offset_mix_enabled = DEFAULT_XVTR_OFFSET_MIX,
    .cat_polling_enabled = DEFAULT_CAT_POLLING,
    .ai_mode = DEFAULT_AI_MODE,
    .peak_hold_enabled = DEFAULT_PEAK_HOLD,
    .peak_hold_duration_ms = DEFAULT_PEAK_HOLD_DURATION,
    .pep_enabled = DEFAULT_PEP_ENABLED,
    .smeter_averaging_enabled = DEFAULT_SMETER_AVERAGING,
    .antenna_switch_enabled = DEFAULT_ANTENNA_SWITCH,
    .wake_on_tx_enabled = DEFAULT_WAKE_ON_TX,
    .auto_filter_b_split_cw_enabled = DEFAULT_AUTO_FILTER_B_SPLIT_CW,
    .solid_filter_graph_enabled = DEFAULT_SOLID_FILTER_GRAPH,
    .second_vfo_shown = DEFAULT_SECOND_VFO_SHOWN,
    .meters_at_top = DEFAULT_METERS_AT_TOP,
    .beside_filter = DEFAULT_BESIDE_FILTER,
    .antenna_touch = DEFAULT_ANTENNA_TOUCH,
    .key_names_shown = DEFAULT_KEY_NAMES_SHOWN,
    .deck_size = DEFAULT_DECK_SIZE,
    .waterfall = DEFAULT_WATERFALL,
    .tx_wave_enabled = DEFAULT_TX_WAVE,
    .sound_gain_db = DEFAULT_SOUND_GAIN,
    .sound_contrast = DEFAULT_SOUND_CONTRAST,
    .sound_averaging = DEFAULT_SOUND_AVERAGING,
    .sound_flatten = DEFAULT_SOUND_FLATTEN,
    .sound_speed = DEFAULT_SOUND_SPEED,
    .sound_colors = DEFAULT_SOUND_COLORS,
    .sound_cleaning = DEFAULT_SOUND_CLEANING,
    .brightness = DEFAULT_BRIGHTNESS,
    .screensaver_timeout = DEFAULT_SCREENSAVER_TIMEOUT,
    .listening = {},
    .listen_speaker = DEFAULT_LISTEN_SPEAKER,
    .listen_usb = DEFAULT_LISTEN_USB,
    .listen_view = DEFAULT_LISTEN_VIEW,
};

static void send_ai_mode_cb(lv_timer_t *timer)
{
    LV_UNUSED(timer);

    cat_polling_set_expected_ai_mode(s_settings.ai_mode);
    const esp_err_t ret = cat_polling_set_ai_mode(s_settings.ai_mode);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "AI mode not restored: %s", esp_err_to_name(ret));
    }
}

void settings_boot(void)
{
    const esp_err_t ret = settings_load(&s_settings);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Settings not loaded, using the defaults: %s", esp_err_to_name(ret));
    }

    screensaver_set_brightness(s_settings.brightness);
    screensaver_set_timeout(s_settings.screensaver_timeout);
    screensaver_set_wake_on_tx(s_settings.wake_on_tx_enabled);

    lv_subject_set_int(&radio_peak_hold_enabled_subject, s_settings.peak_hold_enabled ? 1 : 0);
    lv_subject_set_int(&radio_peak_hold_duration_subject, static_cast<int32_t>(s_settings.peak_hold_duration_ms));
    lv_subject_set_int(&radio_pep_enabled_subject, s_settings.pep_enabled ? 1 : 0);
    lv_subject_set_int(&radio_smeter_averaging_subject, s_settings.smeter_averaging_enabled ? 1 : 0);
    lv_subject_set_int(&radio_solid_filter_graph_subject, s_settings.solid_filter_graph_enabled ? 1 : 0);
    lv_subject_set_int(&radio_second_vfo_shown_subject, static_cast<int32_t>(s_settings.second_vfo_shown));
    lv_subject_set_int(&radio_meters_at_top_subject, static_cast<int32_t>(s_settings.meters_at_top));
    lv_subject_set_int(&radio_beside_filter_subject, static_cast<int32_t>(s_settings.beside_filter));
    lv_subject_set_int(&radio_antenna_touch_subject, static_cast<int32_t>(s_settings.antenna_touch));
    lv_subject_set_int(&radio_key_names_shown_subject, static_cast<int32_t>(s_settings.key_names_shown));
    lv_subject_set_int(&radio_waterfall_subject, static_cast<int>(s_settings.waterfall));
    lv_subject_set_int(&radio_deck_size_subject, static_cast<int>(s_settings.deck_size));
    lv_subject_set_int(&radio_tx_wave_subject, s_settings.tx_wave_enabled ? 1 : 0);
    lv_subject_set_int(&radio_sound_gain_subject, s_settings.sound_gain_db);
    lv_subject_set_int(&radio_sound_contrast_subject, s_settings.sound_contrast);
    lv_subject_set_int(&radio_sound_averaging_subject, static_cast<int>(s_settings.sound_averaging));
    lv_subject_set_int(&radio_sound_flatten_subject, static_cast<int>(s_settings.sound_flatten));
    lv_subject_set_int(&radio_sound_speed_subject, static_cast<int>(s_settings.sound_speed));
    lv_subject_set_int(&radio_sound_colors_subject, static_cast<int>(s_settings.sound_colors));
    lv_subject_set_int(&radio_sound_cleaning_subject, static_cast<int>(s_settings.sound_cleaning));
    lv_subject_set_int(&radio_listen_speaker_subject, static_cast<int>(s_settings.listen_speaker));
    lv_subject_set_int(&radio_listen_usb_subject, static_cast<int>(s_settings.listen_usb));
    if constexpr (kRemoteBuilt) {
        remote_listen_outputs(s_settings.listen_speaker == ui::ListenSound::Filtered,
                              s_settings.listen_usb == ui::ListenSound::Filtered);
    }
    radio_set_xvtr_offset_mix_enabled(s_settings.xvtr_offset_mix_enabled);
    lv_subject_set_int(&radio_auto_filter_b_split_cw_subject, s_settings.auto_filter_b_split_cw_enabled ? 1 : 0);

    antenna_link_set_enabled(s_settings.antenna_switch_enabled);
    cat_polling_set_user_override(s_settings.cat_polling_enabled);

    if (s_settings.ai_mode != AI_MODE_UNKNOWN) {
        lv_timer_t *timer = lv_timer_create(send_ai_mode_cb, AI_MODE_DELAY_MS, NULL);
        lv_timer_set_repeat_count(timer, 1);
    }
}

user_settings_t &settings_in_use(void)
{
    return s_settings;
}

void settings_in_use_save(void)
{
    radio_set_xvtr_offset_mix_enabled(s_settings.xvtr_offset_mix_enabled);  // The parser task uses it
    const esp_err_t ret = settings_request_save(&s_settings);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Settings save not scheduled: %s", esp_err_to_name(ret));
    }
}

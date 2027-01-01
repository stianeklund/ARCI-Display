#include "settings_storage.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include <atomic>

static const char *TAG = "SETTINGS";
static nvs_handle_t settings_nvs_handle = 0;

struct save_request_t {
    user_settings_t settings;
    uint32_t number;
};

// Holds only the newest settings; a later request replaces one not yet written
static QueueHandle_t save_queue = NULL;
static uint32_t last_request = 0;               // Only for the task that asks: the LVGL task
static std::atomic<uint32_t> last_written{0};   // Its number, also when writing failed
static constexpr TickType_t SAVE_QUIET_TICKS = pdMS_TO_TICKS(1000);
static constexpr uint32_t SAVE_TASK_STACK_SIZE = 3584;  // Internal RAM: this task writes flash

static void settings_save_task(void *arg) {
    (void)arg;
    save_request_t request;

    while (true) {
        xQueueReceive(save_queue, &request, portMAX_DELAY);
        // A slider sends many values while it is dragged; write only the last one
        while (xQueueReceive(save_queue, &request, SAVE_QUIET_TICKS) == pdTRUE) {
        }

        esp_err_t err = settings_save(&request.settings);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Settings not saved: %s", esp_err_to_name(err));
        }
        last_written.store(request.number);
    }
}

static esp_err_t start_save_task(void) {
    static StaticQueue_t queue_buffer;
    static uint8_t queue_storage[sizeof(save_request_t)];
    static StaticTask_t task_buffer;
    static StackType_t task_stack[SAVE_TASK_STACK_SIZE];

    save_queue = xQueueCreateStatic(1, sizeof(save_request_t), queue_storage, &queue_buffer);
    TaskHandle_t task = xTaskCreateStaticPinnedToCore(settings_save_task, "settings_save", SAVE_TASK_STACK_SIZE, NULL,
                                                      1, task_stack, &task_buffer, 0);
    return (save_queue != NULL && task != NULL) ? ESP_OK : ESP_FAIL;
}

static bool is_valid_screensaver_timeout(uint8_t minutes) {
    switch (minutes) {
        case SCREENSAVER_DISABLED:
        case SCREENSAVER_5_MIN:
        case SCREENSAVER_10_MIN:
        case SCREENSAVER_15_MIN:
        case SCREENSAVER_30_MIN:
            return true;
        default:
            return false;
    }
}

// A choice is saved as its number. One that is missing or higher than the last choice gives the fallback
template <typename Choice>
static Choice load_choice(const char *key, Choice last, Choice fallback) {
    uint8_t number = 0;
    size_t size = sizeof(number);
    const esp_err_t err = nvs_get_blob(settings_nvs_handle, key, &number, &size);
    return err == ESP_OK && size == sizeof(number) && number <= static_cast<uint8_t>(last) ? static_cast<Choice>(number)
                                                                                           : fallback;
}

template <typename Choice>
static esp_err_t save_choice(const char *key, Choice choice) {
    const uint8_t number = static_cast<uint8_t>(choice);
    const esp_err_t err = nvs_set_blob(settings_nvs_handle, key, &number, sizeof(number));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save %s: %s", key, esp_err_to_name(err));
    }
    return err;
}

static void load_main_screen_choices(user_settings_t *settings) {
    settings->second_vfo_shown = load_choice(KEY_SECOND_VFO_SHOWN, ui::SecondVfoShown::Always, DEFAULT_SECOND_VFO_SHOWN);
    settings->meters_at_top = load_choice(KEY_METERS_AT_TOP, ui::MetersAtTop::Three, DEFAULT_METERS_AT_TOP);
    settings->beside_filter = load_choice(KEY_BESIDE_FILTER, ui::BesideFilter::LastTx, DEFAULT_BESIDE_FILTER);
    settings->antenna_touch = load_choice(KEY_ANTENNA_TOUCH, ui::AntennaTouch::TouchKey, DEFAULT_ANTENNA_TOUCH);
    settings->key_names_shown = load_choice(KEY_KEY_NAMES_SHOWN, ui::KeyNamesShown::TouchKey, DEFAULT_KEY_NAMES_SHOWN);
    settings->waterfall = load_choice(KEY_WATERFALL, ui::Waterfall::Large, DEFAULT_WATERFALL);
    settings->deck_size = load_choice(KEY_DECK_SIZE, ui::DeckSize::Tall, DEFAULT_DECK_SIZE);
    settings->tx_wave_enabled = load_choice(KEY_TX_WAVE, true, DEFAULT_TX_WAVE);
}

static void load_sound_choices(user_settings_t *settings) {
    constexpr int kMost = ui::kSoundGainMost;
    const uint8_t gain = load_choice<uint8_t>(KEY_SOUND_GAIN, 2 * kMost, DEFAULT_SOUND_GAIN + kMost);
    settings->sound_gain_db = static_cast<int8_t>(gain - kMost);
    settings->sound_contrast = load_choice<uint8_t>(KEY_SOUND_CONTRAST, ui::kSoundContrastMost, DEFAULT_SOUND_CONTRAST);
    settings->sound_averaging = load_choice(KEY_SOUND_AVERAGING, ui::SoundAveraging::High, DEFAULT_SOUND_AVERAGING);
    settings->sound_flatten = load_choice(KEY_SOUND_FLATTEN, ui::SoundFlatten::Auto, DEFAULT_SOUND_FLATTEN);
    settings->sound_speed = load_choice(KEY_SOUND_SPEED, ui::SoundSpeed::Rapid, DEFAULT_SOUND_SPEED);
    settings->sound_colors = load_choice(KEY_SOUND_COLORS, ui::SoundColors::Classic, DEFAULT_SOUND_COLORS);
    settings->sound_cleaning = load_choice(KEY_SOUND_CLEANING, ui::SoundCleaning::High, DEFAULT_SOUND_CLEANING);
}

static esp_err_t save_sound_choices(const user_settings_t *settings) {
    const auto gain = static_cast<uint8_t>(settings->sound_gain_db + ui::kSoundGainMost);
    esp_err_t err = save_choice(KEY_SOUND_GAIN, gain);
    if (err == ESP_OK) err = save_choice(KEY_SOUND_CONTRAST, settings->sound_contrast);
    if (err == ESP_OK) err = save_choice(KEY_SOUND_AVERAGING, settings->sound_averaging);
    if (err == ESP_OK) err = save_choice(KEY_SOUND_FLATTEN, settings->sound_flatten);
    if (err == ESP_OK) err = save_choice(KEY_SOUND_SPEED, settings->sound_speed);
    if (err == ESP_OK) err = save_choice(KEY_SOUND_COLORS, settings->sound_colors);
    if (err == ESP_OK) err = save_choice(KEY_SOUND_CLEANING, settings->sound_cleaning);
    return err;
}

static void load_listen_sounds(user_settings_t *settings) {
    settings->listen_speaker = load_choice(KEY_LISTEN_SPEAKER, ui::ListenSound::Wide, DEFAULT_LISTEN_SPEAKER);
    settings->listen_usb = load_choice(KEY_LISTEN_USB, ui::ListenSound::Wide, DEFAULT_LISTEN_USB);
    settings->listen_view = load_choice(KEY_LISTEN_VIEW, ui::ListenView::Wide, DEFAULT_LISTEN_VIEW);
}

static esp_err_t save_listen_sounds(const user_settings_t *settings) {
    esp_err_t err = save_choice(KEY_LISTEN_SPEAKER, settings->listen_speaker);
    if (err == ESP_OK) err = save_choice(KEY_LISTEN_USB, settings->listen_usb);
    if (err == ESP_OK) err = save_choice(KEY_LISTEN_VIEW, settings->listen_view);
    return err;
}

// Of another size, as of another version, it is left out
static void load_listening(user_settings_t *settings) {
    size_t size = sizeof(settings->listening);
    const esp_err_t err = nvs_get_blob(settings_nvs_handle, KEY_LISTENING, &settings->listening, &size);
    if (err != ESP_OK || size != sizeof(settings->listening)) settings->listening = {};
}

static esp_err_t save_listening(const user_settings_t *settings) {
    const esp_err_t err = nvs_set_blob(settings_nvs_handle, KEY_LISTENING, &settings->listening, sizeof(settings->listening));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save %s: %s", KEY_LISTENING, esp_err_to_name(err));
    }
    return err;
}

static esp_err_t save_main_screen_choices(const user_settings_t *settings) {
    esp_err_t err = save_choice(KEY_SECOND_VFO_SHOWN, settings->second_vfo_shown);
    if (err == ESP_OK) err = save_choice(KEY_METERS_AT_TOP, settings->meters_at_top);
    if (err == ESP_OK) err = save_choice(KEY_BESIDE_FILTER, settings->beside_filter);
    if (err == ESP_OK) err = save_choice(KEY_ANTENNA_TOUCH, settings->antenna_touch);
    if (err == ESP_OK) err = save_choice(KEY_KEY_NAMES_SHOWN, settings->key_names_shown);
    if (err == ESP_OK) err = save_choice(KEY_WATERFALL, settings->waterfall);
    if (err == ESP_OK) err = save_choice(KEY_DECK_SIZE, settings->deck_size);
    if (err == ESP_OK) err = save_choice(KEY_TX_WAVE, settings->tx_wave_enabled);
    return err;
}

esp_err_t settings_storage_init(void) {
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &settings_nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS handle: %s", esp_err_to_name(err));
        return err;
    }

    err = start_save_task();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start settings save task");
        return err;
    }

    ESP_LOGI(TAG, "Settings storage initialized");
    return ESP_OK;
}

esp_err_t settings_load(user_settings_t *settings) {
    if (!settings) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (settings_nvs_handle == 0) {
        ESP_LOGE(TAG, "NVS handle not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    esp_err_t err;
    uint8_t value_u8;
    int32_t value_i32;
    size_t required_size;
    
    // Load XVTR offset mix setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_XVTR_OFFSET_MIX, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->xvtr_offset_mix_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded XVTR offset mix: %s", settings->xvtr_offset_mix_enabled ? "ON" : "OFF");
    } else {
        settings->xvtr_offset_mix_enabled = DEFAULT_XVTR_OFFSET_MIX;
        ESP_LOGD(TAG, "XVTR offset mix not found, using default: %s", settings->xvtr_offset_mix_enabled ? "ON" : "OFF");
    }
    
    // Load CAT polling setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_CAT_POLLING, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->cat_polling_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded CAT polling: %s", settings->cat_polling_enabled ? "ON" : "OFF");
    } else {
        settings->cat_polling_enabled = DEFAULT_CAT_POLLING;
        ESP_LOGD(TAG, "CAT polling not found, using default: %s", settings->cat_polling_enabled ? "ON" : "OFF");
    }
    
    // Load AI mode setting
    required_size = sizeof(value_i32);
    err = nvs_get_blob(settings_nvs_handle, KEY_AI_MODE, &value_i32, &required_size);
    if (err == ESP_OK && (value_i32 >= AI_MODE_UNKNOWN && value_i32 <= AI_MODE_ON_BACKUP)) {
        settings->ai_mode = (cat_ai_mode_t)value_i32;
        ESP_LOGD(TAG, "Loaded AI mode: %d", settings->ai_mode);
    } else {
        settings->ai_mode = DEFAULT_AI_MODE;
        ESP_LOGD(TAG, "AI mode not found or invalid, using default: %d", settings->ai_mode);
    }
    
    // Load peak hold setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_PEAK_HOLD, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->peak_hold_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded peak hold: %s", settings->peak_hold_enabled ? "ON" : "OFF");
    } else {
        settings->peak_hold_enabled = DEFAULT_PEAK_HOLD;
        ESP_LOGD(TAG, "Peak hold not found, using default: %s", settings->peak_hold_enabled ? "ON" : "OFF");
    }
    
    // Load peak hold duration setting
    uint32_t value_u32;
    required_size = sizeof(value_u32);
    err = nvs_get_blob(settings_nvs_handle, KEY_PEAK_HOLD_DURATION, &value_u32, &required_size);
    if (err == ESP_OK && value_u32 >= 10 && value_u32 <= 1000) {
        settings->peak_hold_duration_ms = value_u32;
        ESP_LOGD(TAG, "Loaded peak hold duration: %lu ms", settings->peak_hold_duration_ms);
    } else {
        settings->peak_hold_duration_ms = DEFAULT_PEAK_HOLD_DURATION;
        ESP_LOGD(TAG, "Peak hold duration not found or invalid, using default: %d ms", DEFAULT_PEAK_HOLD_DURATION);
    }
    
    // Load PEP enabled setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_PEP_ENABLED, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->pep_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded PEP enabled: %s", settings->pep_enabled ? "ON" : "OFF");
    } else {
        settings->pep_enabled = DEFAULT_PEP_ENABLED;
        ESP_LOGD(TAG, "PEP enabled not found, using default: %s", settings->pep_enabled ? "ON" : "OFF");
    }
    
    // Load S-meter averaging setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_SMETER_AVERAGING, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->smeter_averaging_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded S-meter averaging: %s", settings->smeter_averaging_enabled ? "ON" : "OFF");
    } else {
        settings->smeter_averaging_enabled = DEFAULT_SMETER_AVERAGING;
        ESP_LOGD(TAG, "S-meter averaging not found, using default: %s", settings->smeter_averaging_enabled ? "ON" : "OFF");
    }

    // Load antenna switch setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_ANTENNA_SWITCH, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->antenna_switch_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded antenna switch: %s", settings->antenna_switch_enabled ? "ON" : "OFF");
    } else {
        settings->antenna_switch_enabled = DEFAULT_ANTENNA_SWITCH;
        ESP_LOGD(TAG, "Antenna switch not found, using default: %s", settings->antenna_switch_enabled ? "ON" : "OFF");
    }

    // Load wake-on-TX setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_WAKE_ON_TX, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->wake_on_tx_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded wake on TX: %s", settings->wake_on_tx_enabled ? "ON" : "OFF");
    } else {
        settings->wake_on_tx_enabled = DEFAULT_WAKE_ON_TX;
        ESP_LOGD(TAG, "Wake on TX not found, using default: %s", settings->wake_on_tx_enabled ? "ON" : "OFF");
    }

    // Load auto IF filter B on split+CW setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_AUTO_FILTER_B_SPLIT_CW, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->auto_filter_b_split_cw_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded auto filter B on split+CW: %s", settings->auto_filter_b_split_cw_enabled ? "ON" : "OFF");
    } else {
        settings->auto_filter_b_split_cw_enabled = DEFAULT_AUTO_FILTER_B_SPLIT_CW;
        ESP_LOGD(TAG, "Auto filter B on split+CW not found, using default: %s", settings->auto_filter_b_split_cw_enabled ? "ON" : "OFF");
    }

    // Load solid filter graph setting
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_SOLID_FILTER_GRAPH, &value_u8, &required_size);
    if (err == ESP_OK) {
        settings->solid_filter_graph_enabled = (bool)value_u8;
        ESP_LOGD(TAG, "Loaded solid filter graph: %s", settings->solid_filter_graph_enabled ? "ON" : "OFF");
    } else {
        settings->solid_filter_graph_enabled = DEFAULT_SOLID_FILTER_GRAPH;
        ESP_LOGD(TAG, "Solid filter graph not found, using default: %s", settings->solid_filter_graph_enabled ? "ON" : "OFF");
    }

    load_main_screen_choices(settings);
    load_sound_choices(settings);
    load_listening(settings);
    load_listen_sounds(settings);

    // Load brightness. 0 is refused: the display would start up black
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_BRIGHTNESS, &value_u8, &required_size);
    settings->brightness = (err == ESP_OK && value_u8 > 0) ? value_u8 : DEFAULT_BRIGHTNESS;

    // Load screensaver timeout
    required_size = sizeof(value_u8);
    err = nvs_get_blob(settings_nvs_handle, KEY_SCREENSAVER_TIMEOUT, &value_u8, &required_size);
    settings->screensaver_timeout = (err == ESP_OK && is_valid_screensaver_timeout(value_u8))
                                        ? (screensaver_timeout_t)value_u8
                                        : DEFAULT_SCREENSAVER_TIMEOUT;

    ESP_LOGI(TAG, "Settings loaded: XVTR=%s, CAT=%s, AI=%d, Peak=%s, Duration=%lums, PEP=%s, SMeter_Avg=%s, AntSwitch=%s, WakeOnTx=%s, AutoFiltB=%s, SolidFilter=%s, SecondVfo=%d, MetersAtTop=%d, BesideFilter=%d, AntennaTouch=%d, KeyNames=%d, DeckSize=%d, Waterfall=%d, TxWave=%s, SoundGain=%d, SoundContrast=%u, SoundAvg=%d, SoundFlatten=%d, SoundSpeed=%d, SoundColors=%d, SoundClean=%d, ListenSpeaker=%s, ListenUsb=%s, ListenView=%s, Brightness=%u, Screensaver=%dmin",
             settings->xvtr_offset_mix_enabled ? "ON" : "OFF",
             settings->cat_polling_enabled ? "ON" : "OFF",
             settings->ai_mode,
             settings->peak_hold_enabled ? "ON" : "OFF",
             settings->peak_hold_duration_ms,
             settings->pep_enabled ? "ON" : "OFF",
             settings->smeter_averaging_enabled ? "ON" : "OFF",
             settings->antenna_switch_enabled ? "ON" : "OFF",
             settings->wake_on_tx_enabled ? "ON" : "OFF",
             settings->auto_filter_b_split_cw_enabled ? "ON" : "OFF",
             settings->solid_filter_graph_enabled ? "ON" : "OFF",
             (int)settings->second_vfo_shown,
             (int)settings->meters_at_top,
             (int)settings->beside_filter,
             (int)settings->antenna_touch,
             (int)settings->key_names_shown,
             (int)settings->deck_size,
             (int)settings->waterfall,
             settings->tx_wave_enabled ? "ON" : "OFF",
             settings->sound_gain_db,
             settings->sound_contrast,
             (int)settings->sound_averaging,
             static_cast<int>(settings->sound_flatten),
             static_cast<int>(settings->sound_speed),
             static_cast<int>(settings->sound_colors),
             static_cast<int>(settings->sound_cleaning),
             settings->listen_speaker == ui::ListenSound::Wide ? "WIDE" : "FILTERED",
             settings->listen_usb == ui::ListenSound::Wide ? "WIDE" : "FILTERED",
             settings->listen_view == ui::ListenView::Wide ? "5kHz" : "3.4kHz",
             settings->brightness,
             (int)settings->screensaver_timeout);

    return ESP_OK;
}

esp_err_t settings_save(const user_settings_t *settings) {
    if (!settings) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (settings_nvs_handle == 0) {
        ESP_LOGE(TAG, "NVS handle not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    esp_err_t err;
    uint8_t value_u8;
    int32_t value_i32;
    
    // Save XVTR offset mix
    value_u8 = (uint8_t)settings->xvtr_offset_mix_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_XVTR_OFFSET_MIX, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save XVTR offset mix: %s", esp_err_to_name(err));
        return err;
    }
    
    // Save CAT polling
    value_u8 = (uint8_t)settings->cat_polling_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_CAT_POLLING, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save CAT polling: %s", esp_err_to_name(err));
        return err;
    }
    
    // Save AI mode
    value_i32 = (int32_t)settings->ai_mode;
    err = nvs_set_blob(settings_nvs_handle, KEY_AI_MODE, &value_i32, sizeof(value_i32));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save AI mode: %s", esp_err_to_name(err));
        return err;
    }
    
    // Save peak hold
    value_u8 = (uint8_t)settings->peak_hold_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_PEAK_HOLD, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save peak hold: %s", esp_err_to_name(err));
        return err;
    }
    
    // Save peak hold duration
    uint32_t value_u32 = settings->peak_hold_duration_ms;
    err = nvs_set_blob(settings_nvs_handle, KEY_PEAK_HOLD_DURATION, &value_u32, sizeof(value_u32));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save peak hold duration: %s", esp_err_to_name(err));
        return err;
    }
    
    // Save PEP enabled
    value_u8 = (uint8_t)settings->pep_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_PEP_ENABLED, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save PEP enabled: %s", esp_err_to_name(err));
        return err;
    }
    
    // Save S-meter averaging
    value_u8 = (uint8_t)settings->smeter_averaging_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_SMETER_AVERAGING, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save S-meter averaging: %s", esp_err_to_name(err));
        return err;
    }

    // Save antenna switch
    value_u8 = (uint8_t)settings->antenna_switch_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_ANTENNA_SWITCH, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save antenna switch: %s", esp_err_to_name(err));
        return err;
    }

    // Save wake on TX
    value_u8 = (uint8_t)settings->wake_on_tx_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_WAKE_ON_TX, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save wake on TX: %s", esp_err_to_name(err));
        return err;
    }

    // Save auto IF filter B on split+CW
    value_u8 = (uint8_t)settings->auto_filter_b_split_cw_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_AUTO_FILTER_B_SPLIT_CW, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save auto filter B on split+CW: %s", esp_err_to_name(err));
        return err;
    }

    // Save solid filter graph
    value_u8 = (uint8_t)settings->solid_filter_graph_enabled;
    err = nvs_set_blob(settings_nvs_handle, KEY_SOLID_FILTER_GRAPH, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save solid filter graph: %s", esp_err_to_name(err));
        return err;
    }

    err = save_main_screen_choices(settings);
    if (err == ESP_OK) err = save_sound_choices(settings);
    if (err == ESP_OK) err = save_listening(settings);
    if (err == ESP_OK) err = save_listen_sounds(settings);
    if (err != ESP_OK) {
        return err;
    }

    // Save brightness
    value_u8 = settings->brightness;
    err = nvs_set_blob(settings_nvs_handle, KEY_BRIGHTNESS, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save brightness: %s", esp_err_to_name(err));
        return err;
    }

    // Save screensaver timeout
    value_u8 = (uint8_t)settings->screensaver_timeout;
    err = nvs_set_blob(settings_nvs_handle, KEY_SCREENSAVER_TIMEOUT, &value_u8, sizeof(value_u8));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to save screensaver timeout: %s", esp_err_to_name(err));
        return err;
    }

    // Commit changes to flash
    err = nvs_commit(settings_nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to commit settings: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Settings saved: XVTR=%s, CAT=%s, AI=%d, Peak=%s, Duration=%lums, PEP=%s, SMeter_Avg=%s, AntSwitch=%s, WakeOnTx=%s, AutoFiltB=%s, SolidFilter=%s, SecondVfo=%d, MetersAtTop=%d, BesideFilter=%d, AntennaTouch=%d, KeyNames=%d, DeckSize=%d, Waterfall=%d, TxWave=%s, SoundGain=%d, SoundContrast=%u, SoundAvg=%d, SoundFlatten=%d, SoundSpeed=%d, SoundColors=%d, SoundClean=%d, ListenSpeaker=%s, ListenUsb=%s, ListenView=%s, Brightness=%u, Screensaver=%dmin",
             settings->xvtr_offset_mix_enabled ? "ON" : "OFF",
             settings->cat_polling_enabled ? "ON" : "OFF",
             settings->ai_mode,
             settings->peak_hold_enabled ? "ON" : "OFF",
             settings->peak_hold_duration_ms,
             settings->pep_enabled ? "ON" : "OFF",
             settings->smeter_averaging_enabled ? "ON" : "OFF",
             settings->antenna_switch_enabled ? "ON" : "OFF",
             settings->wake_on_tx_enabled ? "ON" : "OFF",
             settings->auto_filter_b_split_cw_enabled ? "ON" : "OFF",
             settings->solid_filter_graph_enabled ? "ON" : "OFF",
             (int)settings->second_vfo_shown,
             (int)settings->meters_at_top,
             (int)settings->beside_filter,
             (int)settings->antenna_touch,
             (int)settings->key_names_shown,
             (int)settings->deck_size,
             (int)settings->waterfall,
             settings->tx_wave_enabled ? "ON" : "OFF",
             settings->sound_gain_db,
             settings->sound_contrast,
             (int)settings->sound_averaging,
             static_cast<int>(settings->sound_flatten),
             static_cast<int>(settings->sound_speed),
             static_cast<int>(settings->sound_colors),
             static_cast<int>(settings->sound_cleaning),
             settings->listen_speaker == ui::ListenSound::Wide ? "WIDE" : "FILTERED",
             settings->listen_usb == ui::ListenSound::Wide ? "WIDE" : "FILTERED",
             settings->listen_view == ui::ListenView::Wide ? "5kHz" : "3.4kHz",
             settings->brightness,
             (int)settings->screensaver_timeout);

    return ESP_OK;
}

esp_err_t settings_request_save(const user_settings_t *settings) {
    if (!settings) {
        return ESP_ERR_INVALID_ARG;
    }
    if (save_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    const save_request_t request = {*settings, ++last_request};
    xQueueOverwrite(save_queue, &request);
    return ESP_OK;
}

bool settings_save_pending(void) {
    return last_written.load() != last_request;
}

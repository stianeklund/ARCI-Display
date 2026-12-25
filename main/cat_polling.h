#ifndef CAT_POLLING_H
#define CAT_POLLING_H

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

// AI mode values
typedef enum {
    AI_MODE_UNKNOWN = -1,
    AI_MODE_OFF = 0,     // AI0 - No auto info, need polling
    AI_MODE_ON = 2,      // AI2 - Auto info on (no backup)  
    AI_MODE_ON_BACKUP = 4 // AI4 - Auto info on (with backup)
} cat_ai_mode_t;

// Function declarations

/**
 * Initialize the CAT polling manager
 * @return ESP_OK on success, ESP_FAIL on error
 */
esp_err_t cat_polling_init(void);

/**
 * Enable or disable manual polling override
 * @param enabled true to enable polling, false to disable
 */
void cat_polling_set_user_override(bool enabled);

/**
 * Set AI mode and adjust polling accordingly
 * @param mode AI mode to set on radio (AI_MODE_ON or AI_MODE_ON_BACKUP)
 * @return ESP_OK on success, ESP_FAIL on error
 */
esp_err_t cat_polling_set_ai_mode(cat_ai_mode_t mode);

/**
 * Get current AI mode
 * @return Current AI mode
 */
cat_ai_mode_t cat_polling_get_ai_mode(void);

/**
 * Update AI mode from parsed AI command response
 * @param mode Parsed AI mode value
 */
void cat_polling_update_ai_mode(cat_ai_mode_t mode);

/**
 * Initialize expected AI mode from settings (for monitoring)
 * @param mode Expected AI mode from saved settings
 */
void cat_polling_set_expected_ai_mode(cat_ai_mode_t mode);

/**
 * Ask the radio for everything the display shows, one question each 40 ms. LVGL task only
 */
void cat_polling_ask_everything(void);

/**
 * Nothing answers now: the radio is off, the link is lost, or ARCI's updates are off. LVGL task only
 */
void cat_polling_stop_asking(void);

/**
 * Whether the questions of cat_polling_ask_everything() are still going out. LVGL task only
 */
bool cat_polling_is_asking(void);

/**
 * Request memory channel data via MR command
 * @param channel Memory channel number (0-999)
 * @return ESP_OK when the request was queued for sending
 */
esp_err_t cat_polling_request_memory_channel(uint16_t channel);

#endif // CAT_POLLING_H

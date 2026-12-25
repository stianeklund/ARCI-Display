/**
 * @file screensaver.h
 * @brief LCD screensaver to prevent image sticking/ghosting
 *
 * Activates screensaver (blank screen + backlight off) after configurable
 * period of inactivity. Tracks both touch input and radio data activity.
 */
#ifndef SCREENSAVER_H
#define SCREENSAVER_H

#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Screensaver timeout options
 */
typedef enum {
    SCREENSAVER_DISABLED = 0,     ///< Screensaver disabled
    SCREENSAVER_5_MIN = 5,        ///< Activate after 5 minutes
    SCREENSAVER_10_MIN = 10,      ///< Activate after 10 minutes
    SCREENSAVER_15_MIN = 15,      ///< Activate after 15 minutes
    SCREENSAVER_30_MIN = 30,      ///< Activate after 30 minutes
} screensaver_timeout_t;

/**
 * @brief Initialize screensaver module
 *
 * Creates LVGL timer to check inactivity and manage screensaver state.
 * Must be called after LVGL initialization.
 *
 * @return ESP_OK on success
 */
esp_err_t screensaver_init(void);

/**
 * @brief Set screensaver timeout
 *
 * @param timeout Timeout period or SCREENSAVER_DISABLED
 */
void screensaver_set_timeout(screensaver_timeout_t timeout);

/**
 * @brief Get current screensaver timeout setting
 *
 * @return Current timeout value
 */
screensaver_timeout_t screensaver_get_timeout(void);

/**
 * @brief Check if the display is dark, or will be when the last request is done. From any task
 */
bool screensaver_is_active(void);

/**
 * @brief The console is in use: wake the display and start the inactivity time again. From any task
 */
void screensaver_request_wake(void);

/**
 * @brief The console sets the backlight. From any task
 *
 * @param level 1-255 also wakes the display, 0 turns it off until it is touched or woken
 */
void screensaver_request_backlight(uint8_t level);

/**
 * @brief The brightness of the settings, also when it is dragged. Wakes the display. LVGL task only
 *
 * @param level 0 counts as 1: a dark display needs the cover that takes the waking touch
 */
void screensaver_set_brightness(uint8_t level);

/**
 * @brief Enable/disable waking the display on RX->TX transitions
 *
 * @param enabled true to wake display when radio starts transmitting
 */
void screensaver_set_wake_on_tx(bool enabled);

#ifdef __cplusplus
}
#endif

#endif // SCREENSAVER_H

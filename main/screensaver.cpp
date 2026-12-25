/**
 * @file screensaver.cpp
 * @brief LCD screensaver implementation to prevent image sticking
 *
 * Prevents LCD ghosting by blanking screen and turning off backlight after
 * configurable period of touch inactivity.
 */
#include "screensaver.h"

#include <atomic>

#include "gfx/lcd_init.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "lvgl.h"
#include "uart.h"  // For uart_write_raw to notify panel of state changes
#include "radio/radio_subjects.h"  // For radio_tx_status_subject (RX->TX wake)

static const char *TAG = "SCREENSAVER";

// Screensaver state
// settings_boot() sets the timeout and wake on TX before the screens are built
static struct {
    screensaver_timeout_t timeout;
    std::atomic<bool> active;  // Also read by the parser task
    lv_obj_t *overlay_screen;
    lv_timer_t *check_timer;
    bool wake_on_tx_enabled;
} g_screensaver = {
    .timeout = SCREENSAVER_15_MIN,
    .active = false,
    .overlay_screen = NULL,
    .check_timer = NULL,
    .wake_on_tx_enabled = true
};

// What the console asked for: a backlight level (0-255), or one of these. The parser task writes it, a timer in the
// LVGL task does it
static constexpr int kNoRequest = -1;
static constexpr int kWakeRequest = 256;
static constexpr uint32_t kRequestCheckMs = 40;
static std::atomic<int> s_request{kNoRequest};

// Forward declarations
static void screensaver_check_cb(lv_timer_t *timer);
static void screensaver_request_cb(lv_timer_t *timer);
static void screensaver_wake(void);
static void screensaver_activate(void);
static void screensaver_deactivate(void);
static void screensaver_overlay_pressed_cb(lv_event_t *e);
static void screensaver_tx_status_observer_cb(lv_observer_t *observer, lv_subject_t *subject);

// The screens close what a touch meant to wake the display must not reach
static void tell_backlight_level(void) {
    lv_subject_set_int(&radio_backlight_subject, lcd_get_backlight_level());
}

/**
 * @brief Activate screensaver (blank screen + backlight off)
 */
static void screensaver_activate(void) {
    if (g_screensaver.active) {
        return; // Already active
    }

    ESP_LOGI(TAG, "Activating screensaver");

    // A finger that is down now does nothing more
    for (lv_indev_t *indev = lv_indev_get_next(NULL); indev; indev = lv_indev_get_next(indev)) {
        if (lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED) {
            lv_indev_reset(indev, NULL);
            lv_indev_wait_release(indev);
        }
    }

    // Above every screen: a screen can still create keys while the display is dark
    g_screensaver.overlay_screen = lv_obj_create(lv_layer_top());
    if (!g_screensaver.overlay_screen) {
        ESP_LOGE(TAG, "Failed to create screensaver overlay");
        return;
    }

    // Configure overlay: fullscreen, black, opaque, no scrolling
    lv_obj_set_size(g_screensaver.overlay_screen, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(g_screensaver.overlay_screen, 0, 0);
    lv_obj_set_style_bg_color(g_screensaver.overlay_screen, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(g_screensaver.overlay_screen, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_screensaver.overlay_screen, 0, 0);
    lv_obj_set_style_radius(g_screensaver.overlay_screen, 0, 0);
    lv_obj_remove_flag(g_screensaver.overlay_screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_screensaver.overlay_screen, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(g_screensaver.overlay_screen, screensaver_overlay_pressed_cb, LV_EVENT_PRESSED, NULL);

    // Turn off backlight
    lcd_set_backlight_enabled(false);
    tell_backlight_level();

    g_screensaver.active = true;
    ESP_LOGI(TAG, "Screensaver active - backlight off");

    // Notify panel that display is now asleep
    (void) uart_write_raw("UIPS0;", 6);
}

/**
 * @brief Deactivate screensaver (restore display)
 */
static void screensaver_deactivate(void) {
    if (!g_screensaver.active) {
        return; // Not active
    }

    ESP_LOGI(TAG, "Deactivating screensaver");

    // Remove overlay
    if (g_screensaver.overlay_screen) {
        lv_obj_delete(g_screensaver.overlay_screen);
        g_screensaver.overlay_screen = NULL;
    }

    // Restore backlight
    lcd_set_backlight_enabled(true);
    tell_backlight_level();

    g_screensaver.active = false;
    ESP_LOGI(TAG, "Screensaver deactivated - display restored");

    // Notify panel that display is now awake
    (void) uart_write_raw("UIPS1;", 6);
}

static void screensaver_wake(void) {
    lv_display_trigger_activity(NULL);
    screensaver_deactivate();
}

static void light(uint8_t level) {
    lcd_set_backlight_level(level);
    tell_backlight_level();
    screensaver_wake();
}

/**
 * @brief Wake as soon as the overlay is touched, without waiting for the 1 Hz check
 *
 * LVGL ignores the rest of a touch whose object is deleted, so the waking tap does not
 * reach the controls underneath.
 */
static void screensaver_overlay_pressed_cb(lv_event_t *e) {
    LV_UNUSED(e);
    screensaver_deactivate();
}

/**
 * @brief LVGL timer callback to check for inactivity
 *
 * Runs at 1 Hz to check if screensaver should activate. A touch, a transmission or the console ends it.
 * Only tracks touch/display inactivity via LVGL.
 */
static void screensaver_check_cb(lv_timer_t *timer) {
    (void)timer;

    if (g_screensaver.timeout == SCREENSAVER_DISABLED || g_screensaver.active) {
        return;
    }

    // Calculate timeout threshold in milliseconds
    uint32_t threshold_ms = g_screensaver.timeout * 60 * 1000;

    // Get touch/display inactivity time from LVGL
    uint32_t idle_ms = lv_display_get_inactive_time(NULL);

    // Debug logging (verbose level to avoid spam)
    ESP_LOGV(TAG, "Inactivity check: idle=%lu ms, threshold=%lu ms", idle_ms, threshold_ms);

    if (idle_ms >= threshold_ms) {
        ESP_LOGI(TAG, "Inactivity timeout reached (%lu ms >= %lu ms) - activating screensaver",
                 idle_ms, threshold_ms);
        screensaver_activate();
    }
}

/**
 * @brief Do what the console asked for
 */
static void screensaver_request_cb(lv_timer_t *timer) {
    LV_UNUSED(timer);

    int request = s_request.load();
    if (request == kNoRequest) {
        return;
    }

    if (request == 0) {
        // With the overlay, so that the touch that wakes the display does not reach a key nobody sees
        screensaver_activate();
    } else if (request == kWakeRequest) {
        screensaver_wake();
    } else {
        light(static_cast<uint8_t>(request));
    }
    // A newer request stays for the next time
    s_request.compare_exchange_strong(request, kNoRequest);
}

/**
 * @brief Observer callback: wake display when radio transitions RX->TX
 */
static void screensaver_tx_status_observer_cb(lv_observer_t *observer, lv_subject_t *subject) {
    LV_UNUSED(observer);

    if (!g_screensaver.wake_on_tx_enabled) {
        return;
    }

    if (lv_subject_get_int(subject) != 0) {
        ESP_LOGD(TAG, "RX->TX transition - waking display");
        screensaver_wake();
    }
}

// ============================================================================
// Public API
// ============================================================================

esp_err_t screensaver_init(void) {
    ESP_LOGI(TAG, "Initializing screensaver module");

    g_screensaver.active = false;
    g_screensaver.overlay_screen = NULL;

    // Create LVGL timer to check inactivity at 1 Hz
    if (!lvgl_port_lock(100)) {
        ESP_LOGE(TAG, "Failed to acquire LVGL lock for timer creation");
        return ESP_FAIL;
    }

    g_screensaver.check_timer = lv_timer_create(screensaver_check_cb, 1000, NULL);
    if (!g_screensaver.check_timer || !lv_timer_create(screensaver_request_cb, kRequestCheckMs, NULL)) {
        lvgl_port_unlock();
        ESP_LOGE(TAG, "Failed to create screensaver check timer");
        return ESP_FAIL;
    }

    // Wake display on RX->TX transitions, same as a touch
    lv_subject_add_observer(&radio_tx_status_subject, screensaver_tx_status_observer_cb, NULL);

    lvgl_port_unlock();

    ESP_LOGI(TAG, "Screensaver initialized (timeout: %d minutes)", (int)g_screensaver.timeout);
    return ESP_OK;
}

void screensaver_set_timeout(screensaver_timeout_t timeout) {
    ESP_LOGI(TAG, "Setting screensaver timeout to %d minutes", (int)timeout);
    g_screensaver.timeout = timeout;
}

screensaver_timeout_t screensaver_get_timeout(void) {
    return g_screensaver.timeout;
}

bool screensaver_is_active(void) {
    const int request = s_request.load();
    return request == kNoRequest ? g_screensaver.active.load() : request == 0;
}

void screensaver_request_wake(void) {
    // A level that waits also wakes the display
    int waiting = s_request.load();
    while (waiting <= 0 && !s_request.compare_exchange_weak(waiting, kWakeRequest)) {
    }
}

void screensaver_request_backlight(uint8_t level) {
    s_request.store(level);
}

void screensaver_set_brightness(uint8_t level) {
    light(level > 0 ? level : 1);
}

void screensaver_set_wake_on_tx(bool enabled) {
    ESP_LOGI(TAG, "Wake on TX %s", enabled ? "enabled" : "disabled");
    g_screensaver.wake_on_tx_enabled = enabled;
}

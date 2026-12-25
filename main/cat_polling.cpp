#include "cat_polling.h"
#include "cat_parser.h"
#include "radio/radio_subjects.h"
#include "radio/radio_subject_updater.h"
#include "esp_check.h"
#include "uart.h"
#include "esp_log.h"
#include "lvgl.h"
#include "esp_lvgl_port.h"
#include "task_handles.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "CAT_POLLING";

// LVGL mutex timeout for timer operations (ms)
#define LVGL_TIMER_MUTEX_TIMEOUT_MS 100

// Thread-safe LVGL timer wrappers using esp_lvgl_port
static lv_timer_t* safe_lv_timer_create(lv_timer_cb_t cb, uint32_t period, void* user_data) {
    lv_timer_t* timer = NULL;
    if (lvgl_port_lock(LVGL_TIMER_MUTEX_TIMEOUT_MS)) {
        timer = lv_timer_create(cb, period, user_data);
        lvgl_port_unlock();
    } else {
        ESP_LOGW(TAG, "Failed to acquire LVGL lock for timer create");
    }
    return timer;
}

static void safe_lv_timer_pause(lv_timer_t* timer) {
    if (!timer) return;
    if (lvgl_port_lock(LVGL_TIMER_MUTEX_TIMEOUT_MS)) {
        lv_timer_pause(timer);
        lvgl_port_unlock();
    }
}

static void safe_lv_timer_resume(lv_timer_t* timer) {
    if (!timer) return;
    if (lvgl_port_lock(LVGL_TIMER_MUTEX_TIMEOUT_MS)) {
        lv_timer_resume(timer);
        lvgl_port_unlock();
    }
}

// Polling intervals in milliseconds (optimized for ~35% UART traffic reduction)
#define POLLING_INTERVAL_IF    150   // IF command - main status (was 100ms)
#define POLLING_INTERVAL_SM    300   // SM command - S-meter (was 200ms, 3.3Hz is sufficient)
#define POLLING_INTERVAL_RM    100   // RM command - cycles through SWR/PWR/ALC (was 67ms, 300ms cycle)
#define POLLING_INTERVAL_FR    500   // FR command - RX VFO
#define POLLING_INTERVAL_FA    250   // FA command - VFO A frequency (was 200ms)
#define POLLING_INTERVAL_FB    250   // FB command - VFO B frequency (was 200ms)
#define POLLING_INTERVAL_FT    500   // FT command - TX VFO
#define POLLING_INTERVAL_FILTER 2000 // SH/SL filter commands - check every 2 seconds
#define POLLING_INTERVAL_AI_STATUS 10000 // AI status monitoring - check every 10 seconds
#define AGC_QUERY_INTERVAL_MS 1000   // Retry AGC read until response is received
static constexpr int kModeFm = 4;

// Polling manager state
typedef struct {
    bool polling_enabled;           // Manual polling enable/disable
    bool user_polling_override;     // User override for polling
    cat_ai_mode_t ai_mode;          // Current AI mode
    cat_ai_mode_t expected_ai_mode; // Expected AI mode for persistence monitoring
} cat_polling_state_t;

static cat_polling_state_t g_polling_state = {
    .polling_enabled = false,
    .user_polling_override = false, 
    .ai_mode = AI_MODE_UNKNOWN,
    .expected_ai_mode = AI_MODE_UNKNOWN,
};

// LVGL timers for polling
static lv_timer_t *timer_if = NULL;
static lv_timer_t *timer_sm = NULL;
static lv_timer_t *timer_rm = NULL;
static lv_timer_t *timer_fr = NULL;
static lv_timer_t *timer_fa = NULL;
static lv_timer_t *timer_fb = NULL;
static lv_timer_t *timer_ft = NULL;

// RM meter type cycling state (1=SWR, 2=COMP/PWR, 3=ALC)
static uint8_t s_rm_meter_index = 0;
static const char *s_rm_meter_commands[] = {"RM1;", "RM2;", "RM3;"};
#define RM_METER_COUNT 3

// Boot sequence state
static lv_timer_t *boot_seq_timer = NULL;
static size_t boot_seq_index = 0;
static bool boot_seq_done = false;

// ARCI and the radio tell these only when they change, and the menu (EX) not even then. Asking them again
// corrects the display after a lost message. One each time, so each of them once a minute
#define ASK_AGAIN_INTERVAL_MS 10000
static const char *const asked_again[] = {"UIXD;", "EX0560000;", "FR;", "FT;", "LK;", "FS;"};
static const size_t asked_again_len = sizeof(asked_again) / sizeof(asked_again[0]);
static size_t asked_again_index = 0;

static void boot_seq_timer_cb(lv_timer_t *timer);
static void ask_again_timer_cb(lv_timer_t *timer);
static void agc_query_timer_cb(lv_timer_t *timer);

// Commands to populate the state of the display once the radio said that it is on (PS1)
static const char *boot_sequence[] = {
    // First whether ARCI adds the transverter offset: it tells what the frequencies after it mean
    "UIXD;",
    // Query key status/state so parser updates internal/UI state
    "AI;", "IF;", "TS;", "TP;", "PR;", "FR;", "FT;", "MD;", "ML;", "FA;", "FB;",
    "FL;", "GC;", "NT;", "XT;", "MC;", "RT;", "SH;", "SL;", "SP;", "SQ0;", "TO;", "PC;",
    "NR;", "NB;", "PA;", "RA;", "AC;", "VX;", "AG0;", "RG;", "LK;", "AN;", "FS;",
    // Query filter mode settings (EX028=SSB, EX029=SSB-DATA)
    // These determine if SH/SL are High/Low cut or Width/Shift
    "EX0280000;", "EX0290000;",
    // Query Radio Menu items
    "EX0060000;", "EX0400000;", "EX0530000;",
    "EX0710000;", "EX0720000;", "EX0730000;", "EX0740000;",
    // Transverter offset and menu
    "XO;", "EX0560000;"
};
static const size_t boot_sequence_len = sizeof(boot_sequence) / sizeof(boot_sequence[0]);

// Forward declarations
static void polling_timer_if_cb(lv_timer_t *timer);
static void polling_timer_sm_cb(lv_timer_t *timer);
static void polling_timer_rm_cb(lv_timer_t *timer);
static void polling_timer_fr_cb(lv_timer_t *timer);
static void polling_timer_fa_cb(lv_timer_t *timer);
static void polling_timer_fb_cb(lv_timer_t *timer);
static void polling_timer_ft_cb(lv_timer_t *timer);
static void polling_timer_ai_status_monitor_cb(lv_timer_t *timer);
static void update_polling_state(void);
static void start_polling_timers(void);
static void stop_polling_timers(void);

esp_err_t cat_polling_init(void) {
    ESP_LOGI(TAG, "Initializing CAT polling manager");
    
    // Initialize state
    g_polling_state.polling_enabled = false;
    g_polling_state.user_polling_override = false;
    g_polling_state.ai_mode = AI_MODE_UNKNOWN;
    g_polling_state.expected_ai_mode = AI_MODE_UNKNOWN;
    
    // Made here and not later: the parser task must not wait for the LVGL lock (0 = wait forever)
    lvgl_port_lock(0);
    boot_seq_timer = lv_timer_create(boot_seq_timer_cb, 40, NULL); // ~25 Hz pacing
    if (boot_seq_timer) lv_timer_pause(boot_seq_timer);
    const bool all_made = boot_seq_timer &&
                          lv_timer_create(agc_query_timer_cb, AGC_QUERY_INTERVAL_MS, NULL) &&
                          lv_timer_create(polling_timer_ai_status_monitor_cb, POLLING_INTERVAL_AI_STATUS, NULL) &&
                          lv_timer_create(ask_again_timer_cb, ASK_AGAIN_INTERVAL_MS, NULL);
    lvgl_port_unlock();
    if (!all_made) return ESP_ERR_NO_MEM;

    // Check if polling should start immediately (in case user override is already enabled)
    update_polling_state();
    
    ESP_LOGI(TAG, "CAT polling manager initialized");
    return ESP_OK;
}

void cat_polling_set_user_override(bool enabled) {
    ESP_LOGI(TAG, "Setting user polling override: %s", enabled ? "enabled" : "disabled");
    
    g_polling_state.user_polling_override = enabled;
    update_polling_state();
}

bool cat_polling_get_user_override(void) {
    return g_polling_state.user_polling_override;
}

esp_err_t cat_polling_set_ai_mode(cat_ai_mode_t mode) {
    if (mode != AI_MODE_OFF && mode != AI_MODE_ON && mode != AI_MODE_ON_BACKUP) {
        ESP_LOGE(TAG, "Invalid AI mode for setting: %d", mode);
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "Setting AI mode to: AI%d", mode);
    
    char cmd[8];
    snprintf(cmd, sizeof(cmd), "AI%d;", mode);
    
    esp_err_t ret = uart_write_message(cmd);
    if (ret == ESP_OK) {
        cat_ai_mode_t old_mode = g_polling_state.ai_mode;
        g_polling_state.ai_mode = mode;
        g_polling_state.expected_ai_mode = mode; // Track what we expect the radio to be set to
        
        bool old_polling_enabled = g_polling_state.polling_enabled;
        update_polling_state();
        bool new_polling_enabled = g_polling_state.polling_enabled;
        
        // If polling state didn't change, we still need to notify UI about AI mode change
        if (old_polling_enabled == new_polling_enabled && old_mode != mode) {
            ESP_LOGI(TAG, "AI mode changed from %d to %d, notifying UI", old_mode, mode);
            radio_subject_notify_async(&radio_cat_polling_state_subject);
        }
    }
    
    return ret;
}

cat_ai_mode_t cat_polling_get_ai_mode(void) {
    return g_polling_state.ai_mode;
}

void cat_polling_update_ai_mode(cat_ai_mode_t mode) {
    if (g_polling_state.ai_mode == mode) {
        update_polling_state(); // Call to ensure consistency, but no extra notification needed
        return; // No change
    }

    ESP_LOGI(TAG, "AI mode updated to: %d", mode);
    g_polling_state.ai_mode = mode;

    // Auto-set expected_ai_mode if not yet established (e.g. during boot).
    // This enables mismatch recovery and AI status monitoring from the first
    // AI response, not only after the user presses the AI button.
    if (g_polling_state.expected_ai_mode == AI_MODE_UNKNOWN &&
        (mode == AI_MODE_ON || mode == AI_MODE_ON_BACKUP)) {
        ESP_LOGI(TAG, "Auto-setting expected AI mode to %d (first AI response)", mode);
        g_polling_state.expected_ai_mode = mode;
    }

    // Check for AI mode mismatch if we have an expected mode set
    if (g_polling_state.expected_ai_mode != AI_MODE_UNKNOWN &&
        g_polling_state.expected_ai_mode != mode &&
        (g_polling_state.expected_ai_mode == AI_MODE_ON || g_polling_state.expected_ai_mode == AI_MODE_ON_BACKUP)) {
        ESP_LOGW(TAG, "AI mode mismatch detected! Expected: %d, Actual: %d. Attempting recovery.",
                 g_polling_state.expected_ai_mode, mode);

        // Attempt to restore expected AI mode
        char recovery_cmd[8];
        snprintf(recovery_cmd, sizeof(recovery_cmd), "AI%d;", g_polling_state.expected_ai_mode);
        esp_err_t ret = uart_write_message(recovery_cmd);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to send AI recovery command: %s", esp_err_to_name(ret));
        } else {
            ESP_LOGI(TAG, "Sent AI recovery command: %s", recovery_cmd);
        }
        return; // Don't update state yet, wait for response
    }

    bool old_polling_enabled = g_polling_state.polling_enabled;
    update_polling_state(); // This will update g_polling_state.polling_enabled and notify if the state flips
    bool new_polling_enabled = g_polling_state.polling_enabled;

    // If the polling state did not change (e.g., switching from AI2 to AI4),
    // the UI would not have been notified from update_polling_state().
    // We must send a notification here to ensure the button text updates.
    if (old_polling_enabled == new_polling_enabled) {
        radio_subject_notify_async(&radio_cat_polling_state_subject);
    }
}

// Private functions

static void update_polling_state(void) {
    bool should_poll = false;

    // The user_polling_override is a master switch from the UI.
    // If it's OFF, we never poll.
    // If it's ON, we always poll regardless of AI mode or CAT connection status.
    if (g_polling_state.user_polling_override) {
        should_poll = true;
    } else {
        // UI switch is OFF, so never poll.
        should_poll = false;
    }

    if (should_poll != g_polling_state.polling_enabled) {
        ESP_LOGI(TAG, "Polling state changed: %s -> %s (UI switch: %s)",
                 g_polling_state.polling_enabled ? "enabled" : "disabled",
                 should_poll ? "enabled" : "disabled",
                 g_polling_state.user_polling_override ? "ON" : "OFF");

        g_polling_state.polling_enabled = should_poll;

        if (should_poll) {
            start_polling_timers();
        } else {
            stop_polling_timers();
        }

        // Notify UI about polling state change (marshalled to LVGL task)
        radio_subject_notify_async(&radio_cat_polling_state_subject);
    }
}

static void start_polling_timers(void) {
    ESP_LOGI(TAG, "Starting polling timers");

    // Query current state immediately to ensure UI is up to date
    // This prevents display issues when FB updates arrive before FT state is known
    ESP_LOGI(TAG, "Querying current VFO and frequency state");
    uart_write_message("FR;FT;FA;FB;");

    // Create timers if they don't exist (all wrapped with mutex protection)
    if (timer_if == NULL) {
        timer_if = safe_lv_timer_create(polling_timer_if_cb, POLLING_INTERVAL_IF, NULL);
    }
    if (timer_sm == NULL) {
        timer_sm = safe_lv_timer_create(polling_timer_sm_cb, POLLING_INTERVAL_SM, NULL);
    }
    if (timer_rm == NULL) {
        timer_rm = safe_lv_timer_create(polling_timer_rm_cb, POLLING_INTERVAL_RM, NULL);
    }
    if (timer_fr == NULL) {
        timer_fr = safe_lv_timer_create(polling_timer_fr_cb, POLLING_INTERVAL_FR, NULL);
    }
    if (timer_fa == NULL) {
        timer_fa = safe_lv_timer_create(polling_timer_fa_cb, POLLING_INTERVAL_FA, NULL);
    }
    if (timer_fb == NULL) {
        timer_fb = safe_lv_timer_create(polling_timer_fb_cb, POLLING_INTERVAL_FB, NULL);
    }
    if (timer_ft == NULL) {
        timer_ft = safe_lv_timer_create(polling_timer_ft_cb, POLLING_INTERVAL_FT, NULL);
    }
    // Note: Filter polling removed - SH/SL commands only sent during boot sequence

    // Resume timers
    safe_lv_timer_resume(timer_if);
    safe_lv_timer_resume(timer_sm);
    safe_lv_timer_resume(timer_rm);
    safe_lv_timer_resume(timer_fr);
    safe_lv_timer_resume(timer_fa);
    safe_lv_timer_resume(timer_fb);
    safe_lv_timer_resume(timer_ft);
}

static void stop_polling_timers(void) {
    ESP_LOGI(TAG, "Stopping polling timers");

    // Pause timers (safe wrappers handle NULL check)
    safe_lv_timer_pause(timer_if);
    safe_lv_timer_pause(timer_sm);
    safe_lv_timer_pause(timer_rm);
    safe_lv_timer_pause(timer_fr);
    safe_lv_timer_pause(timer_fa);
    safe_lv_timer_pause(timer_fb);
    safe_lv_timer_pause(timer_ft);
}

// Timer callback functions

static void polling_timer_if_cb(lv_timer_t *timer) {
    (void)timer;

    if (g_polling_state.polling_enabled) {
        esp_err_t ret = uart_write_message("IF;");
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send IF command: %s", esp_err_to_name(ret));
        }
    }
}

static void polling_timer_sm_cb(lv_timer_t *timer) {
    (void)timer;
    
    if (g_polling_state.polling_enabled) {
        esp_err_t ret = uart_write_message("SM0;");
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send SM command: %s", esp_err_to_name(ret));
        }
    }
}

static void polling_timer_rm_cb(lv_timer_t *timer) {
    (void)timer;

    if (g_polling_state.polling_enabled) {
        // Cycle through RM1 (SWR), RM2 (COMP/PWR), RM3 (ALC) to get all meter readings
        // This ensures we poll all three meter types, not just the user-selected one
        const char *cmd = s_rm_meter_commands[s_rm_meter_index];
        esp_err_t ret = uart_write_message(cmd);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send %s command: %s", cmd, esp_err_to_name(ret));
        }

        // Advance to next meter type for next poll cycle
        s_rm_meter_index = (s_rm_meter_index + 1) % RM_METER_COUNT;
    }
}

static void polling_timer_fr_cb(lv_timer_t *timer) {
    (void)timer;
    
    if (g_polling_state.polling_enabled) {
        esp_err_t ret = uart_write_message("FR;");
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send FR command: %s", esp_err_to_name(ret));
        }
    }
}

static void polling_timer_fa_cb(lv_timer_t *timer) {
    (void)timer;
    
    if (g_polling_state.polling_enabled) {
        esp_err_t ret = uart_write_message("FA;");
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send FA command: %s", esp_err_to_name(ret));
        }
    }
}

static void polling_timer_fb_cb(lv_timer_t *timer) {
    (void)timer;
    
    if (g_polling_state.polling_enabled) {
        esp_err_t ret = uart_write_message("FB;");
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send FB command: %s", esp_err_to_name(ret));
        }
    }
}

static void polling_timer_ft_cb(lv_timer_t *timer) {
    (void)timer;
    
    if (g_polling_state.polling_enabled) {
        esp_err_t ret = uart_write_message("FT;");
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Failed to send FT command: %s", esp_err_to_name(ret));
        }
    }
}


static void polling_timer_ai_status_monitor_cb(lv_timer_t *timer) {
    (void)timer;
    
    if (g_polling_state.expected_ai_mode != AI_MODE_ON && 
        g_polling_state.expected_ai_mode != AI_MODE_ON_BACKUP) {
        return; // Not monitoring AI0 or unknown modes
    }
    
    ESP_LOGD(TAG, "AI status monitoring check - expected: AI%d, current: AI%d", 
             g_polling_state.expected_ai_mode, g_polling_state.ai_mode);
    
    // Send AI query to check current mode
    esp_err_t ret = uart_write_message("AI;");
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to send AI status check: %s", esp_err_to_name(ret));
    }
}

void cat_polling_set_expected_ai_mode(cat_ai_mode_t mode) {
    g_polling_state.expected_ai_mode = mode;
    ESP_LOGI(TAG, "Expected AI mode set to: %d", mode);
}

static void agc_query_timer_cb(lv_timer_t *timer) {
    if (lv_subject_get_int(&radio_agc_subject) >= 0) {
        lv_timer_pause(timer);
        return;
    }

    // The radio has no AGC in FM and refuses the question
    const int mode = lv_subject_get_int(&radio_mode_subject);
    if (mode <= 0 || mode == kModeFm) return;

    esp_err_t ret = uart_write_message("GC;");
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to send AGC query: %s", esp_err_to_name(ret));
    }
}

static void ask_again_timer_cb(lv_timer_t *timer) {
    LV_UNUSED(timer);

    // Not before the radio said that it is on, and not while transmitting: the meters need the line more
    if (!boot_seq_done || lv_subject_get_int(&radio_tx_status_subject) != 0) return;

    const char *cmd = asked_again[asked_again_index];
    asked_again_index = (asked_again_index + 1) % asked_again_len;
    const esp_err_t ret = uart_write_message(cmd);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "%s not asked again: %s", cmd, esp_err_to_name(ret));
    }
}

static void boot_seq_timer_cb(lv_timer_t *timer) {
    if (boot_seq_index >= boot_sequence_len) {
        lv_timer_pause(timer);
        boot_seq_done = true;
        ESP_LOGI(TAG, "CAT boot sequence completed");
        return;
    }
    const char *cmd = boot_sequence[boot_seq_index++];
    esp_err_t ret = uart_write_message(cmd);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Boot seq send failed (%s): %s", esp_err_to_name(ret), cmd);
    }
}

void cat_polling_ask_everything(void) {
    ESP_LOGI(TAG, "Starting CAT boot sequence (%u cmds)", (unsigned)boot_sequence_len);
    boot_seq_index = 0;
    lv_timer_resume(boot_seq_timer);
}

void cat_polling_stop_asking(void) {
    boot_seq_done = false;
    lv_timer_pause(boot_seq_timer);
}

// ============================================================================
// Memory Channel Polling
// ============================================================================

esp_err_t cat_polling_request_memory_channel(uint16_t channel) {
    if (channel > 999) {
        ESP_LOGW(TAG, "Invalid memory channel: %u", channel);
        return ESP_ERR_INVALID_ARG;
    }

    // Build MR command: MR0[hundreds][tens][units];
    // P1=0 (simplex), P2=hundreds digit, P3=last two digits
    char cmd[16];
    snprintf(cmd, sizeof(cmd), "MR0%d%02d;", channel / 100, channel % 100);

    ESP_LOGI(TAG, "Requesting memory channel %u: %s", channel, cmd);
    esp_err_t ret = uart_write_message(cmd);
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "Failed to send MR command: %s", esp_err_to_name(ret));
    }
    return ret;
}

#include "ntp_client.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include <sys/time.h>
#include <time.h>

static const char *TAG = "NTP_CLIENT";

#define NTP_SERVER "pool.ntp.org"

esp_err_t init_ntp_client(void) {
    ESP_LOGI(TAG, "Initializing NTP client");

    // Ensure timezone is UTC for consistent UI display
    setenv("TZ", "UTC", 1);
    tzset();

    // Deinit any previous SNTP instance (idempotent safety)
    esp_netif_sntp_deinit();

    // Configure SNTP
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(NTP_SERVER);
    config.sync_cb = ntp_sync_callback;

    esp_err_t ret = esp_netif_sntp_init(&config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SNTP init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // Some IDF versions require explicit start
    ret = esp_netif_sntp_start();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) { // INVALID_STATE means already started
        ESP_LOGE(TAG, "SNTP start failed: %s", esp_err_to_name(ret));
        esp_netif_sntp_deinit();
        return ret;
    }

    ESP_LOGI(TAG, "SNTP started; syncing asynchronously in background");
    return ESP_OK;
}

void deinit_ntp_client(void) {
    ESP_LOGI(TAG, "Stopping and deinitializing NTP client");
    esp_netif_sntp_deinit();
}

void ntp_sync_callback(struct timeval *tv) {
    (void) tv;  // SNTP has set the clock of the system already
    ESP_LOGI(TAG, "Time synchronized");
}

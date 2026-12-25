#ifndef NTP_CLIENT_H
#define NTP_CLIENT_H
#include "esp_err.h"
#include <time.h>

esp_err_t init_ntp_client(void);
void deinit_ntp_client(void);
esp_err_t ntp_get_time(struct tm *timeinfo);
// SNTP calls this after it has set the clock
void ntp_sync_callback(struct timeval *tv);

#endif // NTP_CLIENT_H

#ifndef LOG_OVER_CAT_H
#define LOG_OVER_CAT_H

#include "driver/uart.h"
#include "esp_err.h"

/**
 * Sends the ESP-IDF log over the CAT port, for boards whose USB port is the only serial line.
 * Each message goes out in one piece between two control bytes that CAT never uses, so
 * tools/usb_cat_link.py can separate the two. Call after the driver of that port is installed; it
 * may be called again when the driver is reinstalled. Messages wait in the driver's buffer, so the
 * last ones before a crash or restart can be missing.
 */
esp_err_t log_over_cat_start(uart_port_t port);

#endif // LOG_OVER_CAT_H

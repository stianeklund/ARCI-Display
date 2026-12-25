#include "log_over_cat.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace {

// Keep in step with LOG_START and LOG_END in tools/usb_cat_link.py
constexpr char LOG_START = 0x1E;
constexpr char LOG_END = 0x1F;
constexpr size_t MESSAGE_SIZE = 384;
constexpr TickType_t LOCK_TIMEOUT = pdMS_TO_TICKS(50);

uart_port_t s_port = UART_NUM_0;
StaticSemaphore_t s_mutex_storage;
SemaphoreHandle_t s_mutex = nullptr;
// Static, because several logging tasks have small stacks
char s_message[MESSAGE_SIZE];

int write_log(const char *format, va_list args)
{
    // A message is dropped when the lock is busy for too long, or when the driver itself logs
    // from inside the write below
    if (xSemaphoreTake(s_mutex, LOCK_TIMEOUT) != pdTRUE) {
        return 0;
    }
    constexpr size_t TEXT_SIZE = MESSAGE_SIZE - 2; // room for both markers
    s_message[0] = LOG_START;
    const int wanted = vsnprintf(&s_message[1], TEXT_SIZE, format, args);
    if (wanted > 0) {
        const size_t length = std::min(static_cast<size_t>(wanted), TEXT_SIZE - 1);
        s_message[1 + length] = LOG_END;
        uart_write_bytes(s_port, s_message, length + 2);
    }
    xSemaphoreGive(s_mutex);
    return wanted;
}

} // namespace

esp_err_t log_over_cat_start(const uart_port_t port)
{
    if (!uart_is_driver_installed(port)) {
        return ESP_ERR_INVALID_STATE;
    }
    s_port = port;
    if (s_mutex == nullptr) {
        s_mutex = xSemaphoreCreateMutexStatic(&s_mutex_storage);
    }
    esp_log_set_vprintf(write_log);
    return ESP_OK;
}

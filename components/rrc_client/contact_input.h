#pragma once

#include <cstdint>

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rrc {

// A contact that one task watches: an interrupt on its edges, then held for the debounce time. That task only, but for
// the interrupt and the timer, which only wake it.
class ContactInput {
public:
    struct Config {
        gpio_num_t pin;  // Set up as an input with pull-up, and the GPIO interrupt service installed
        TaskHandle_t task;
        uint32_t wake_bits;  // Of the task's notification
        uint32_t hold_ms;
    };

    ContactInput() = default;
    ContactInput(const ContactInput &) = delete;
    ContactInput &operator=(const ContactInput &) = delete;

    // Wakes the task with the bits, once at the start
    esp_err_t init(const Config &config);

    // For each wake-up with the bits. Returns the contact to report: true is closed
    bool update();

private:
    static void on_edge(void *input);
    static void on_hold_over(void *input);
    bool read_closed() const;
    void hold(bool closed);

    Config config_{};
    esp_timer_handle_t timer_ = nullptr;
    bool holding_ = false;
    bool closed_ = false;
};

}  // namespace rrc

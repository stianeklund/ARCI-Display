#pragma once

#include "esp_err.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rrc {

// The PTT contact: an interrupt on its edges, then held for the debounce time. Engine task only, but for the
// interrupt and the timer, which only wake it.
class PttInput {
public:
    PttInput() = default;
    PttInput(const PttInput &) = delete;
    PttInput &operator=(const PttInput &) = delete;

    // The pin is set up with the key pins (KeyInputs::init). Wakes `engine` with engine_event::kPtt, once at the start
    esp_err_t init(TaskHandle_t engine);

    // For each kPtt. Returns the contact to report: true is closed
    bool update();

private:
    static void on_edge(void *input);
    static void on_hold_over(void *input);
    void hold(bool closed);

    TaskHandle_t engine_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;
    bool holding_ = false;
    bool closed_ = false;
};

}  // namespace rrc

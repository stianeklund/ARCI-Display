#pragma once

#include "driver/gpio.h"
#include "esp_err.h"

namespace rrc {

// For tests that key by themselves: a contact of a pin with pull-up closes when the pin gets a pull-down instead, and
// opens when it gets the pull-up back. The pin stays an input, so the real pin, interrupt and engine are used.
inline void set_contact(gpio_num_t pin, bool closed) {
    ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_set_pull_mode(pin, closed ? GPIO_PULLDOWN_ONLY : GPIO_PULLUP_ONLY));
}

}  // namespace rrc

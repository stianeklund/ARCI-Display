#pragma once

#include <array>

#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keyer_runner.h"
#include "sdkconfig.h"

namespace rrc {

// On the header. Each contact closes to GND, with the pull-up of the chip.
#if CONFIG_P4_BOARD_GUITION_M3_DEV
constexpr gpio_num_t kDotPin = GPIO_NUM_32;
constexpr gpio_num_t kDashPin = GPIO_NUM_33;
constexpr gpio_num_t kStraightKeyPin = GPIO_NUM_20;
#else
constexpr gpio_num_t kDotPin = GPIO_NUM_28;
constexpr gpio_num_t kDashPin = GPIO_NUM_29;
constexpr gpio_num_t kStraightKeyPin = GPIO_NUM_30;
#endif
constexpr gpio_num_t kPttPin = static_cast<gpio_num_t>(CONFIG_RRC_PTT_PIN);

constexpr gpio_num_t line_pin(KeyLine line) {
    constexpr std::array<gpio_num_t, kKeyLines> pins = {kDotPin, kDashPin, kStraightKeyPin};
    return pins[static_cast<size_t>(line)];
}

// The key pins: an interrupt on both edges for each line that keys
class KeyInputs final : public KeyPins {
public:
    KeyInputs() = default;
    KeyInputs(const KeyInputs &) = delete;
    KeyInputs &operator=(const KeyInputs &) = delete;

    // The interrupts stay off until arm(). An edge is then recorded in `latch` and wakes `engine`.
    // Both must live for good, as this object must.
    esp_err_t init(KeyLatch &latch, TaskHandle_t engine);

    Contacts read() override;
    void arm(KeyLine line) override;

private:
    struct Line {
        KeyLatch *latch = nullptr;
        TaskHandle_t engine = nullptr;
        KeyLine line = KeyLine::kDot;
    };

    static void on_edge(void *line);

    std::array<Line, kKeyLines> lines_{};
};

}  // namespace rrc

#pragma once

#include <array>
#include <atomic>

#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keyer_runner.h"
#include "sdkconfig.h"
#include "start_check.h"

namespace rrc {

// On the header. Each contact closes to GND, with the pull-up of the chip.
constexpr gpio_num_t kDotPin = static_cast<gpio_num_t>(CONFIG_RRC_DOT_PIN);
constexpr gpio_num_t kDashPin = static_cast<gpio_num_t>(CONFIG_RRC_DASH_PIN);
constexpr gpio_num_t kStraightKeyPin = static_cast<gpio_num_t>(CONFIG_RRC_STRAIGHT_KEY_PIN);
constexpr gpio_num_t kPttPin = static_cast<gpio_num_t>(CONFIG_RRC_PTT_PIN);

constexpr gpio_num_t line_pin(KeyLine line) {
    constexpr std::array<gpio_num_t, kKeyLines> pins = {kDotPin, kDashPin, kStraightKeyPin};
    return pins[static_cast<size_t>(line)];
}

// The key pins: an interrupt on both edges for each line that keys, and for the start check also on PTT
class KeyInputs final : public KeyPins, public StartPins {
public:
    KeyInputs() = default;
    KeyInputs(const KeyInputs &) = delete;
    KeyInputs &operator=(const KeyInputs &) = delete;

    // The interrupts stay off until arm(). An edge is then recorded in `latch` and wakes `engine`.
    // Both must live for good, as this object must.
    esp_err_t init(KeyLatch &latch, TaskHandle_t engine);

    Contacts read() override;
    void arm(KeyLine line) override;
    void disarm(KeyLine line) override;

    // For the start check
    uint8_t closed() override;
    void arm(uint8_t contacts) override;
    bool take_ptt_edge() { return ptt_edge_.exchange(false); }
    // After the check: the interrupt of the PTT pin is free for who follows the contact
    void release_ptt();

private:
    struct Line {
        KeyLatch *latch = nullptr;
        TaskHandle_t engine = nullptr;
        KeyLine line = KeyLine::kDot;
    };

    static void on_edge(void *line);
    static void on_ptt_edge(void *inputs);

    std::array<Line, kKeyLines> lines_{};
    TaskHandle_t engine_ = nullptr;
    std::atomic<bool> ptt_edge_{false};
};

}  // namespace rrc

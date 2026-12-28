#include "key_inputs.h"

#include <algorithm>
#include <array>

#include "board_audio_pins.h"
#include "engine_events.h"
#include "esp_check.h"
#include "esp_timer.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_KEYS";

// The pins of this board that have another job. The contacts' pins are chosen in the configuration
constexpr std::array kOtherJobs = {
    // The two CAT ports: the display's, and ARCI's radio side
    CONFIG_CAT_UART_TX_PIN, CONFIG_CAT_UART_RX_PIN, CONFIG_RRC_CAT_TX_PIN, CONFIG_RRC_CAT_RX_PIN,
    // Codec and amplifier
    board_audio::kMclkPin, board_audio::kBclkPin, board_audio::kWsPin, board_audio::kDataOutPin,
    board_audio::kDataInPin, board_audio::kAmplifierPin,
    // I2C of codec and touch, touch reset and backlight (main/gfx/lcd_config.h), and the board's RS485
    7, 8, 23, 26, 27,
#if CONFIG_P4_BOARD_GUITION_M3_DEV
    // Ethernet, which also has 35, the BOOT button. The board's own touch connector, and its battery voltage
    28, 29, 30, 31, 34, 49, 50, 51, 52, 21, 22, 53,
#endif
    // WiFi: the ESP32-C6 over SDIO
    CONFIG_ESP_HOSTED_HOST_SDIO_PIN_CMD, CONFIG_ESP_HOSTED_HOST_SDIO_PIN_CLK, CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D0,
    CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D1, CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D2, CONFIG_ESP_HOSTED_HOST_SDIO_PIN_D3,
    CONFIG_ESP_HOSTED_HOST_RESET_GPIO,
    // USB, and the UART of the log
    24, 25, 37, 38,
};
constexpr std::array kContactPins = {CONFIG_RRC_PTT_PIN, CONFIG_RRC_DOT_PIN, CONFIG_RRC_DASH_PIN,
                                     CONFIG_RRC_STRAIGHT_KEY_PIN};

// True if the pin has no other job, another contact's included
consteval bool pin_is_free(int pin) {
    return std::ranges::find(kOtherJobs, pin) == kOtherJobs.end() && std::ranges::count(kContactPins, pin) == 1;
}

static_assert(pin_is_free(CONFIG_RRC_PTT_PIN), "RRC_PTT_PIN: this pin has another job on the board");
static_assert(pin_is_free(CONFIG_RRC_DOT_PIN), "RRC_DOT_PIN: this pin has another job on the board");
static_assert(pin_is_free(CONFIG_RRC_DASH_PIN), "RRC_DASH_PIN: this pin has another job on the board");
static_assert(pin_is_free(CONFIG_RRC_STRAIGHT_KEY_PIN),
              "RRC_STRAIGHT_KEY_PIN: this pin has another job on the board");

}  // namespace

// No GPIO glitch filter: the P4's flex filter got stuck on bouncing contacts and then gave the wrong level.
esp_err_t KeyInputs::init(KeyLatch &latch, TaskHandle_t engine) {
    gpio_config_t config = {};
    config.pin_bit_mask =
        (1ULL << kDotPin) | (1ULL << kDashPin) | (1ULL << kStraightKeyPin) | (1ULL << kPttPin);
    config.mode = GPIO_MODE_INPUT;
    config.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_RETURN_ON_ERROR(gpio_config(&config), TAG, "Key pins");

    // Shared with other drivers, which may have installed it already
    const esp_err_t ret = gpio_install_isr_service(0);
    ESP_RETURN_ON_FALSE(ret == ESP_OK || ret == ESP_ERR_INVALID_STATE, ret, TAG, "GPIO interrupt service");

    for (size_t i = 0; i < kKeyLines; ++i) {
        Line &line = lines_[i];
        line.latch = &latch;
        line.engine = engine;
        line.line = static_cast<KeyLine>(i);
        const gpio_num_t pin = line_pin(line.line);

        ESP_RETURN_ON_ERROR(gpio_isr_handler_add(pin, on_edge, &line), TAG, "Interrupt of GPIO%d", pin);
    }
    engine_ = engine;
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(kPttPin, on_ptt_edge, this), TAG, "Interrupt of GPIO%d", kPttPin);
    return ESP_OK;
}

// One interrupt, then none until the engine arms the line again: bounce and noise cannot flood the CPU. The type is
// set to disabled, because gpio_intr_disable() would let a later edge stay pending and fire on enable.
// A spike is over by the time the pin is read here, a press is not. So only a pin that reads closed is latched; any
// other edge just wakes the engine, which reads the pins itself.
void KeyInputs::on_edge(void *context) {
    Line &line = *static_cast<Line *>(context);
    const gpio_num_t pin = line_pin(line.line);
    gpio_set_intr_type(pin, GPIO_INTR_DISABLE);
    line.latch->record(line.line, static_cast<uint32_t>(esp_timer_get_time()), gpio_get_level(pin) == 0);
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(line.engine, engine_event::kKey, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

// As on_edge(): one interrupt, then none until armed again
void KeyInputs::on_ptt_edge(void *context) {
    KeyInputs &inputs = *static_cast<KeyInputs *>(context);
    gpio_set_intr_type(kPttPin, GPIO_INTR_DISABLE);
    inputs.ptt_edge_.store(true);
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(inputs.engine_, engine_event::kKey, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

uint8_t KeyInputs::closed() {
    const Contacts now = read();
    return static_cast<uint8_t>((now.dot ? line_bit(KeyLine::kDot) : 0) | (now.dash ? line_bit(KeyLine::kDash) : 0) |
                                (now.straight ? line_bit(KeyLine::kStraight) : 0) | (now.ptt ? kPttContactBit : 0));
}

void KeyInputs::arm(uint8_t contacts) {
    for (size_t i = 0; i < kKeyLines; ++i) {
        const auto line = static_cast<KeyLine>(i);
        if ((contacts & line_bit(line)) != 0) {
            arm(line);
        }
    }
    if ((contacts & kPttContactBit) != 0) {
        gpio_set_intr_type(kPttPin, GPIO_INTR_ANYEDGE);
    }
}

void KeyInputs::release_ptt() {
    gpio_set_intr_type(kPttPin, GPIO_INTR_DISABLE);
    ESP_ERROR_CHECK_WITHOUT_ABORT(gpio_isr_handler_remove(kPttPin));
}

Contacts KeyInputs::read() {
    return {
        .dot = gpio_get_level(kDotPin) == 0,
        .dash = gpio_get_level(kDashPin) == 0,
        .straight = gpio_get_level(kStraightKeyPin) == 0,
        .ptt = gpio_get_level(kPttPin) == 0,
    };
}

void KeyInputs::arm(KeyLine line) {
    gpio_set_intr_type(line_pin(line), GPIO_INTR_ANYEDGE);
}

void KeyInputs::disarm(KeyLine line) {
    gpio_set_intr_type(line_pin(line), GPIO_INTR_DISABLE);
}

}  // namespace rrc

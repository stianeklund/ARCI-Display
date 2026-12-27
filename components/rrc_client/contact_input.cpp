#include "contact_input.h"

#include "esp_check.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_INPUT";

}  // namespace

esp_err_t ContactInput::init(const Config &config) {
    config_ = config;
    esp_timer_create_args_t timer = {};
    timer.callback = on_hold_over;
    timer.arg = this;
    timer.name = "rrc_contact";
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer, &timer_), TAG, "Hold-off timer");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(config_.pin, on_edge, this), TAG, "Interrupt of GPIO%d", config_.pin);
    xTaskNotify(config_.task, config_.wake_bits, eSetBits);  // The contact as it is now, then the interrupt is armed
    return ESP_OK;
}

// One interrupt, then none until the hold-off is over: bounce cannot flood the CPU
void ContactInput::on_edge(void *context) {
    ContactInput &input = *static_cast<ContactInput *>(context);
    gpio_set_intr_type(input.config_.pin, GPIO_INTR_DISABLE);
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(input.config_.task, input.config_.wake_bits, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

void ContactInput::on_hold_over(void *context) {
    const ContactInput &input = *static_cast<ContactInput *>(context);
    xTaskNotify(input.config_.task, input.config_.wake_bits, eSetBits);
}

bool ContactInput::read_closed() const {
    return gpio_get_level(config_.pin) == 0;
}

void ContactInput::hold(bool closed) {
    closed_ = closed;
    holding_ = true;
    (void)esp_timer_stop(timer_);  // It may not be running
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_start_once(timer_, config_.hold_ms * 1000));
}

bool ContactInput::update() {
    if (!holding_) {
        hold(read_closed());  // An edge
        return closed_;
    }
    holding_ = false;
    gpio_set_intr_type(config_.pin, GPIO_INTR_ANYEDGE);  // Before the read, so that no change falls between them
    const bool closed = read_closed();
    if (closed != closed_) {
        gpio_set_intr_type(config_.pin, GPIO_INTR_DISABLE);
        hold(closed);
    }
    return closed_;
}

}  // namespace rrc

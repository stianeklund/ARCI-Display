#include "ptt_input.h"

#include "contact_debounce.h"
#include "driver/gpio.h"
#include "engine_events.h"
#include "esp_check.h"
#include "key_inputs.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_PTT";

bool read_closed() {
    return gpio_get_level(kPttPin) == 0;
}

}  // namespace

esp_err_t PttInput::init(TaskHandle_t engine) {
    engine_ = engine;
    esp_timer_create_args_t timer = {};
    timer.callback = on_hold_over;
    timer.arg = this;
    timer.name = "rrc_ptt";
    ESP_RETURN_ON_ERROR(esp_timer_create(&timer, &timer_), TAG, "Hold-off timer");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(kPttPin, on_edge, this), TAG, "Interrupt of GPIO%d", kPttPin);
    notify_engine(engine_, engine_event::kPtt);  // The contact as it is now, then the interrupt is armed
    return ESP_OK;
}

// One interrupt, then none until the hold-off is over: bounce cannot flood the CPU
void PttInput::on_edge(void *context) {
    PttInput &input = *static_cast<PttInput *>(context);
    gpio_set_intr_type(kPttPin, GPIO_INTR_DISABLE);
    BaseType_t woken = pdFALSE;
    xTaskNotifyFromISR(input.engine_, engine_event::kPtt, eSetBits, &woken);
    portYIELD_FROM_ISR(woken);
}

void PttInput::on_hold_over(void *context) {
    notify_engine(static_cast<PttInput *>(context)->engine_, engine_event::kPtt);
}

void PttInput::hold(bool closed) {
    closed_ = closed;
    holding_ = true;
    (void)esp_timer_stop(timer_);  // It may not be running
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_timer_start_once(timer_, ContactDebounce::kHoldMs * 1000));
}

bool PttInput::update() {
    if (!holding_) {
        hold(read_closed());  // An edge
        return closed_;
    }
    holding_ = false;
    gpio_set_intr_type(kPttPin, GPIO_INTR_ANYEDGE);  // Before the read, so that no change falls between them
    const bool closed = read_closed();
    if (closed != closed_) {
        gpio_set_intr_type(kPttPin, GPIO_INTR_DISABLE);
        hold(closed);
    }
    return closed_;
}

}  // namespace rrc

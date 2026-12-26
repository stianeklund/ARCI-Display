#include "filter_choice.h"

#include "esp_log.h"
#include "lvgl.h"
#include "radio/filter_choice_keeper.h"
#include "radio_model.h"
#include "radio_settings.h"
#include "settings_boot.h"
#include "uart.h"

namespace {
constexpr char kTag[] = "FILTER_CHOICE";
constexpr uint32_t kCheckMs = 1000;

// ARCI can switch the filter of the radio when it gets the choice, so not on air
bool arci_can_take_it() {
    const RadioModel &radio = radio_model();
    return radio.answers() != RadioModel::Answers::None && radio.transmit_known() && !radio.transmit().transmitting() &&
           !radio.transmit().tuner_active();
}

void check(lv_timer_t *timer) {
    using Message = radio::FilterChoiceKeeper::Message;
    if (!arci_can_take_it()) return;
    auto &keeper = *static_cast<radio::FilterChoiceKeeper *>(lv_timer_get_user_data(timer));
    const bool chosen = settings_in_use().auto_filter_b_split_cw_enabled;
    const bool in_arci = radio_settings().value(radio::RadioSetting::FilterFollowsVfo) > 0;
    const Message message = keeper.next(chosen, in_arci, lv_tick_get());
    if (message == Message::None) return;
    if (message == Message::Restore) ESP_LOGI(kTag, "ARCI had another choice, now %s again", chosen ? "on" : "off");
    const char *command = message == Message::Ask ? "UIFF;" : chosen ? "UIFF1;" : "UIFF0;";
    if (uart_write_message(command) != ESP_OK) ESP_LOGW(kTag, "%s not sent, tried again later", command);
}
}  // namespace

void filter_choice_keep() {
    static radio::FilterChoiceKeeper keeper;
    lv_timer_create(check, kCheckMs, &keeper);
}

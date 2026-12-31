#include "ui.h"

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "filter_choice.h"
#include "macro_library.h"
#include "main_view.h"
#include "memory_monitor.h"
#include "radio_model.h"
#include "settings_boot.h"
#include "settings_view.h"

namespace {
constexpr char kTag[] = "UI_INIT";
constexpr uint32_t kLockTimeoutMs = 5000;

lv_obj_t *s_main_screen = nullptr;
}  // namespace

void ui_init(void)
{
    if (!lvgl_port_lock(kLockTimeoutMs)) {
        ESP_LOGE(kTag, "No LVGL lock: the screens are not created");
        return;
    }

    settings_boot();
    ESP_ERROR_CHECK(macro_library_init());
    if (const esp_err_t error = radio_model().start(); error != ESP_OK) {
        ESP_LOGE(kTag, "The state of the radio is not followed: %s", esp_err_to_name(error));
    }
    filter_choice_keep();

    log_heap_status("Before main screen");
    s_main_screen = main_view_create();
    ESP_ERROR_CHECK(s_main_screen != nullptr ? ESP_OK : ESP_ERR_NO_MEM);
    log_heap_status("After main screen");
    ui_show_main();

    lvgl_port_unlock();
}

void ui_show_main(void)
{
    lv_screen_load(s_main_screen);
}

void ui_show_settings(void)
{
    settings_view_open();
}

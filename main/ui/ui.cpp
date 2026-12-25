#include "ui.h"

#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "macro_library.h"
#include "main_view.h"
#include "memory_monitor.h"
#include "radio_model.h"
#include "screens/ui_Screen2.h"
#include "settings_boot.h"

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

    lv_display_t *display = lv_display_get_default();
    lv_display_set_theme(display, lv_theme_default_init(display, lv_palette_main(LV_PALETTE_BLUE),
                                                        lv_palette_main(LV_PALETTE_RED), true, LV_FONT_DEFAULT));
    settings_boot();
    ESP_ERROR_CHECK(macro_library_init());
    if (const esp_err_t error = radio_model().start(); error != ESP_OK) {
        ESP_LOGE(kTag, "The state of the radio is not followed: %s", esp_err_to_name(error));
    }

    log_heap_status("Before main screen");
    s_main_screen = main_view_create();
    log_heap_status("After main screen");
    // Created now, because it takes too long for a touch, and it asks the radio for its CW menu
    ui_Screen2_screen_init();
    log_heap_status("After settings screen");
    ui_show_main();

    lvgl_port_unlock();
}

void ui_show_main(void)
{
    lv_screen_load(s_main_screen);
}

void ui_show_settings(void)
{
    lv_screen_load(ui_Screen2);
}

// The saved settings with a flash memory made of a map
#include "settings_storage.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "nvs.h"

namespace {
std::map<std::string, std::string> s_flash;
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

template <typename T>
void store(const char *key, T value) {
    s_flash[key] = std::string(reinterpret_cast<const char *>(&value), sizeof value);
}

user_settings_t load() {
    user_settings_t settings = {};
    check(settings_load(&settings) == ESP_OK, "loading");
    return settings;
}

// All that the firmware before the choice of the meters saved, and none of it the default
void store_older_settings() {
    s_flash.clear();
    store<uint8_t>("xvtr_mix", 1);
    store<uint8_t>("cat_polling", 1);
    store<int32_t>("ai_mode", 4);
    store<uint8_t>("peak_hold", 1);
    store<uint32_t>("peak_duration", 250);
    store<uint8_t>("pep_enabled", 0);
    store<uint8_t>("smeter_avg", 0);
    store<uint8_t>("ant_switch", 1);
    store<uint8_t>("wake_on_tx", 0);
    store<uint8_t>("auto_filt_b_cw", 1);
    store<uint8_t>("solid_filter", 1);
    store<uint8_t>("brightness", 77);
    store<uint8_t>("saver_timeout", 30);
}

void check_older_settings(const user_settings_t &s) {
    check(s.xvtr_offset_mix_enabled && s.cat_polling_enabled && s.ai_mode == AI_MODE_ON_BACKUP && s.peak_hold_enabled &&
              s.peak_hold_duration_ms == 250 && !s.pep_enabled && !s.smeter_averaging_enabled &&
              s.antenna_switch_enabled && !s.wake_on_tx_enabled && s.auto_filter_b_split_cw_enabled &&
              s.solid_filter_graph_enabled && s.brightness == 77 && s.screensaver_timeout == SCREENSAVER_30_MIN,
          "older settings stay as they were");
}

void test_empty_flash() {
    s_flash.clear();
    const user_settings_t settings = load();
    check(settings.meters_at_top == ui::MetersAtTop::Three, "three meters are the default");
    check(settings.brightness == DEFAULT_BRIGHTNESS, "the default brightness");
}

void test_older_settings() {
    store_older_settings();
    const user_settings_t settings = load();
    check_older_settings(settings);
    check(settings.meters_at_top == ui::MetersAtTop::Three, "three meters with older settings");
}

void test_choice_is_kept() {
    store_older_settings();
    user_settings_t settings = load();
    settings.meters_at_top = ui::MetersAtTop::OneLarge;
    check(settings_save(&settings) == ESP_OK, "saving");
    const user_settings_t again = load();
    check(again.meters_at_top == ui::MetersAtTop::OneLarge, "one large meter is kept");
    check_older_settings(again);
    for (const auto &[key, value] : s_flash) check(key.size() <= 15, "a key of NVS has at most 15 characters");
}

void test_damaged_choice() {
    store<uint8_t>(KEY_METERS_AT_TOP, 9);
    check(load().meters_at_top == ui::MetersAtTop::Three, "an unknown choice gives the default");
}

// The task that writes does not run here
void test_pending() {
    check(!settings_save_pending(), "nothing is waiting at the start");
    const user_settings_t settings = load();
    check(settings_request_save(&settings) == ESP_OK && settings_save_pending(), "a save is waiting until it is written");
}
}  // namespace

esp_err_t nvs_open(const char *, nvs_open_mode_t, nvs_handle_t *handle) {
    *handle = 1;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t, const char *key, void *value, size_t *length) {
    const auto found = s_flash.find(key);
    if (found == s_flash.end() || found->second.size() > *length) return ESP_FAIL;
    *length = found->second.size();
    std::memcpy(value, found->second.data(), *length);
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t, const char *key, const void *value, size_t length) {
    s_flash[key] = std::string(static_cast<const char *>(value), length);
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t) { return ESP_OK; }

int main() {
    check(settings_storage_init() == ESP_OK, "the start");
    test_empty_flash();
    test_older_settings();
    test_choice_is_kept();
    test_damaged_choice();
    test_pending();
    if (s_failures == 0) std::printf("settings storage: good\n");
    return s_failures != 0;
}

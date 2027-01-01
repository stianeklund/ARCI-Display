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

void check_default_choices(const user_settings_t &s, const char *what) {
    check(s.second_vfo_shown == ui::SecondVfoShown::InSplit && s.meters_at_top == ui::MetersAtTop::Three &&
              s.beside_filter == ui::BesideFilter::Signal && s.antenna_touch == ui::AntennaTouch::ShowOnly &&
              s.key_names_shown == ui::KeyNamesShown::Press && s.waterfall == ui::Waterfall::Off && !s.tx_wave_enabled, what);
    check(s.deck_size == ui::DeckSize::Slim, what);
    check(s.sound_gain_db == 0 && s.sound_contrast == 5 && s.sound_averaging == ui::SoundAveraging::Off &&
              s.sound_flatten == ui::SoundFlatten::Auto && s.sound_speed == ui::SoundSpeed::Fast && s.sound_colors == ui::SoundColors::Blue,
          what);
    check(s.sound_cleaning == ui::SoundCleaning::Off, what);
    check(s.listen_speaker == ui::ListenSound::Filtered && s.listen_usb == ui::ListenSound::Wide, what);
    check(s.listen_view == ui::ListenView::Wide, what);
}

void test_empty_flash() {
    s_flash.clear();
    const user_settings_t settings = load();
    check_default_choices(settings, "an empty flash");
    check(settings.brightness == DEFAULT_BRIGHTNESS, "the default brightness");
    check(settings.solid_filter_graph_enabled, "the filter is solid by default");
}

void test_saved_outline_stays() {
    s_flash.clear();
    store<uint8_t>("solid_filter", 0);
    check(!load().solid_filter_graph_enabled, "a saved outline filter stays an outline");
}

void test_older_settings() {
    store_older_settings();
    const user_settings_t settings = load();
    check_older_settings(settings);
    check_default_choices(settings, "older settings");
}

// The first version with a choice of the meters did not have the other choices
void test_only_the_meters_were_saved() {
    store_older_settings();
    store<uint8_t>("meters_at_top", 0);
    user_settings_t settings = load();
    check_older_settings(settings);
    check(settings.meters_at_top == ui::MetersAtTop::OneLarge, "one large meter stays after an update");
    settings.meters_at_top = ui::MetersAtTop::Three;
    check_default_choices(settings, "the other choices after an update");
}

void test_choices_are_kept() {
    store_older_settings();
    user_settings_t settings = load();
    settings.second_vfo_shown = ui::SecondVfoShown::Always;
    settings.meters_at_top = ui::MetersAtTop::OneLarge;
    settings.beside_filter = ui::BesideFilter::LastTx;
    settings.antenna_touch = ui::AntennaTouch::TouchKey;
    settings.waterfall = ui::Waterfall::Large;
    settings.tx_wave_enabled = true;
    for (const auto names : {ui::KeyNamesShown::Off, ui::KeyNamesShown::PressAndHold, ui::KeyNamesShown::TouchKey}) {
        settings.key_names_shown = names;
        check(settings_save(&settings) == ESP_OK, "saving");
        const user_settings_t again = load();
        check(again.second_vfo_shown == ui::SecondVfoShown::Always &&
                  again.meters_at_top == ui::MetersAtTop::OneLarge && again.beside_filter == ui::BesideFilter::LastTx &&
                  again.antenna_touch == ui::AntennaTouch::TouchKey &&
                  again.key_names_shown == names && again.waterfall == ui::Waterfall::Large && again.tx_wave_enabled, "the choices are kept");
        check_older_settings(again);
    }
    for (const auto &[key, value] : s_flash) check(key.size() <= 15, "a key of NVS has at most 15 characters");
}

void test_deck_size() {
    store_older_settings();
    user_settings_t settings = load();
    for (const auto deck : {ui::DeckSize::Tall, ui::DeckSize::Slim}) {
        settings.deck_size = deck;
        check(settings_save(&settings) == ESP_OK, "saving the deck size");
        const user_settings_t again = load();
        check(again.deck_size == deck, "the deck size is kept");
        check_older_settings(again);
    }
    store<uint8_t>("deck_size", 2);
    check(load().deck_size == ui::DeckSize::Slim, "a deck size that is no choice");
}

// How the picture of the sound is drawn. A number that is not one of the choices counts as none
void test_sound_choices() {
    store_older_settings();
    user_settings_t settings = load();
    for (const int gain : {-12, -1, 0, 12}) {
        settings.sound_gain_db = static_cast<int8_t>(gain);
        settings.sound_contrast = static_cast<uint8_t>(gain < 0 ? 0 : 10);
        settings.sound_averaging = ui::SoundAveraging::High;
        const auto flatten = gain < 0 ? ui::SoundFlatten::Off : gain == 0 ? ui::SoundFlatten::On : ui::SoundFlatten::Auto;
        settings.sound_flatten = flatten;
        const auto speed = gain == -12  ? ui::SoundSpeed::Rapid
                           : gain < 0  ? ui::SoundSpeed::Fast
                           : gain == 0 ? ui::SoundSpeed::Slow
                                       : ui::SoundSpeed::Long;
        settings.sound_speed = speed;
        const auto colors = gain < 0 ? ui::SoundColors::Blue : ui::SoundColors::Classic;
        settings.sound_colors = colors;
        const auto cleaning = gain < 0 ? ui::SoundCleaning::Low : ui::SoundCleaning::High;
        settings.sound_cleaning = cleaning;
        check(settings_save(&settings) == ESP_OK, "saving the sound");
        const user_settings_t again = load();
        check(again.sound_gain_db == gain && again.sound_contrast == (gain < 0 ? 0 : 10) &&
                  again.sound_averaging == ui::SoundAveraging::High && again.sound_flatten == flatten &&
                  again.sound_speed == speed && again.sound_colors == colors && again.sound_cleaning == cleaning,
              "how the sound is drawn is kept");
        check_older_settings(again);
    }
    store<uint8_t>("sound_gain", 25);
    store<uint8_t>("sound_contrast", 11);
    store<uint8_t>("sound_avg", 4);
    store<uint8_t>("sound_flatten", 3);
    store<uint8_t>("sound_speed", 4);
    store<uint8_t>("sound_colors", 2);
    store<uint8_t>("sound_clean", 3);
    const user_settings_t bad = load();
    check(bad.sound_gain_db == 0 && bad.sound_contrast == 5 && bad.sound_averaging == ui::SoundAveraging::Off &&
              bad.sound_flatten == ui::SoundFlatten::Auto && bad.sound_speed == ui::SoundSpeed::Fast &&
              bad.sound_colors == ui::SoundColors::Blue && bad.sound_cleaning == ui::SoundCleaning::Off,
          "numbers that are no choice");
    // Of a version whose flatten was only off and on
    for (const uint8_t number : {0, 1}) {
        store<uint8_t>("sound_flatten", number);
        check(load().sound_flatten == (number == 0 ? ui::SoundFlatten::Off : ui::SoundFlatten::On),
              "flatten stays as it was saved");
    }
    // Of a version that had the other four settings of the picture, but no speed
    settings.sound_speed = ui::SoundSpeed::Slow;
    check(settings_save(&settings) == ESP_OK, "saving the sound");
    check(s_flash.erase("sound_speed") == 1, "the speed has its own key");
    const user_settings_t before = load();
    check(before.sound_speed == ui::SoundSpeed::Fast && before.sound_contrast == settings.sound_contrast &&
              before.sound_flatten == settings.sound_flatten,
          "without a saved speed the waterfall is fast");
    // Of a version that had the speed, but no choice of colors
    settings.sound_colors = ui::SoundColors::Classic;
    check(settings_save(&settings) == ESP_OK, "saving the sound");
    check(s_flash.erase("sound_colors") == 1, "the colors have their own key");
    check(load().sound_colors == ui::SoundColors::Blue, "without saved colors the waterfall is blue");
}

// Where the listening filter is heard, each on its own
void test_listen_sounds() {
    store_older_settings();
    user_settings_t settings = load();
    for (const auto speaker : {ui::ListenSound::Filtered, ui::ListenSound::Wide}) {
        for (const auto usb : {ui::ListenSound::Filtered, ui::ListenSound::Wide}) {
            settings.listen_speaker = speaker;
            settings.listen_usb = usb;
            check(settings_save(&settings) == ESP_OK, "saving who hears the filter");
            const user_settings_t again = load();
            check(again.listen_speaker == speaker && again.listen_usb == usb, "who hears the filter is kept");
            check_older_settings(again);
        }
    }
    for (const auto view : {ui::ListenView::Voice, ui::ListenView::Wide, ui::ListenView::Voice}) {
        settings.listen_view = view;
        check(settings_save(&settings) == ESP_OK, "saving the view of SSB");
        check(load().listen_view == view, "the view of SSB is kept");
    }
    for (const auto &[key, value] : s_flash) check(key.size() <= 15, "a key of NVS has at most 15 characters");
    check(s_flash.erase("listen_speaker") == 1 && s_flash.erase("listen_usb") == 1 &&
              s_flash.erase("listen_view") == 1, "they have keys of their own");
    const user_settings_t before = load();
    check(before.listen_speaker == ui::ListenSound::Filtered && before.listen_usb == ui::ListenSound::Wide &&
              before.listen_view == ui::ListenView::Wide, "as they come without saved ones");
}

// Displays that had a choice for the large filter and for the touch of the functions still have the numbers
void test_keys_without_a_use() {
    constexpr const char *kKeys[] = {"large_filter", "function_touch"};
    for (const uint8_t number : {0, 1, 2, 255}) {
        store_older_settings();
        for (const char *key : kKeys) store<uint8_t>(key, number);
        const user_settings_t settings = load();
        check_older_settings(settings);
        check_default_choices(settings, "a key of an older version");
        check(settings_save(&settings) == ESP_OK, "saving beside a key of an older version");
        for (const char *key : kKeys) {
            check(s_flash[key] == std::string(1, static_cast<char>(number)), "a key of an older version is left alone");
        }
    }
}

// Waterfall was off or on before it had a second size. Those numbers keep their meaning
void test_saved_waterfall() {
    constexpr ui::Waterfall kSaved[] = {ui::Waterfall::Off, ui::Waterfall::Small, ui::Waterfall::Large};
    for (const uint8_t number : {0, 1, 2}) {
        store_older_settings();
        store<uint8_t>(KEY_WATERFALL, number);
        check(load().waterfall == kSaved[number], "a saved Waterfall");
    }
}

// The names of the F-keys got a fourth choice. The numbers of the others keep their meaning
void test_saved_key_names() {
    constexpr ui::KeyNamesShown kSaved[] = {ui::KeyNamesShown::Off, ui::KeyNamesShown::Press, ui::KeyNamesShown::PressAndHold,
                                            ui::KeyNamesShown::TouchKey};
    for (const uint8_t number : {0, 1, 2, 3}) {
        store_older_settings();
        store<uint8_t>(KEY_KEY_NAMES_SHOWN, number);
        check(load().key_names_shown == kSaved[number], "a saved choice of the F-key labels");
    }
}

void test_damaged_choices() {
    const char *const keys[] = {KEY_SECOND_VFO_SHOWN, KEY_METERS_AT_TOP, KEY_ANTENNA_TOUCH, KEY_KEY_NAMES_SHOWN,
                                KEY_WATERFALL,        KEY_TX_WAVE,       KEY_LISTEN_SPEAKER,
                                KEY_LISTEN_USB};
    for (const uint8_t number : {4, 9, 255}) {
        store_older_settings();
        for (const char *key : keys) store<uint8_t>(key, number);
        check_default_choices(load(), "a number that is no choice gives the default");
    }
    store<uint8_t>(KEY_SECOND_VFO_SHOWN, 2);
    store<uint8_t>(KEY_METERS_AT_TOP, 2);
    store<uint8_t>(KEY_ANTENNA_TOUCH, 2);
    store<uint8_t>(KEY_TX_WAVE, 2);
    store<uint8_t>(KEY_WATERFALL, 3);
    store<uint8_t>(KEY_LISTEN_SPEAKER, 2);
    store<uint8_t>(KEY_LISTEN_USB, 2);
    check_default_choices(load(), "2 is no choice where there are two");
    for (const char *key : keys) s_flash[key] = "";
    check_default_choices(load(), "a choice without a number gives the default");
    check_older_settings(load());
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
    test_saved_outline_stays();
    test_older_settings();
    test_only_the_meters_were_saved();
    test_choices_are_kept();
    test_keys_without_a_use();
    test_saved_waterfall();
    test_listen_sounds();
    test_deck_size();
    test_sound_choices();
    test_saved_key_names();
    test_damaged_choices();
    test_pending();
    if (s_failures == 0) std::printf("settings storage: good\n");
    return s_failures != 0;
}

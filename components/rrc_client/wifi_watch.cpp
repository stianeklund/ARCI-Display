#include "wifi_watch.h"

#include <cstring>

#include "engine_events.h"
#include "esp_check.h"
#include "esp_netif.h"
#include "esp_wifi.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_WIFI";

}  // namespace

esp_err_t WifiWatch::start(TaskHandle_t engine) {
    engine_ = engine;
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, this), TAG, "IP events");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP, on_event, this), TAG,
                        "IP events");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, this), TAG,
                        "WiFi events");

    // The address may have come before the handlers were there
    esp_netif_t *station = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info = {};
    if (station != nullptr && esp_netif_is_netif_up(station) && esp_netif_get_ip_info(station, &info) == ESP_OK &&
        info.ip.addr != 0) {
        set_address(info.ip.addr);
    }
    return ESP_OK;
}

// Event loop task
void WifiWatch::on_event(void *context, esp_event_base_t base, int32_t id, void *data) {
    WifiWatch &watch = *static_cast<WifiWatch *>(context);
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        watch.set_address(static_cast<const ip_event_got_ip_t *>(data)->ip_info.ip.addr);
    } else {
        watch.set_address(0);
    }
}

void WifiWatch::set_address(uint32_t address) {
    const uint32_t before = address_.exchange(address);
    if (before == address) {
        return;  // Each failed attempt to connect reports a disconnect
    }
    if (before != 0) {
        downs_.fetch_add(1);
    }
    notify_engine(engine_, engine_event::kWifi);
}

WifiWatch::State WifiWatch::read() const {
    State state;
    const uint32_t address = address_.load();
    state.up = address != 0;
    std::memcpy(state.address.data(), &address, state.address.size());  // Network order is a.b.c.d
    state.downs = downs_.load();
    return state;
}

}  // namespace rrc

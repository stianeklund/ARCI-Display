// The messages of the antenna server, given to the client as the component gives them: a buffer and a length, with no
// zero at the end. There is no network.
#include "websocket_client.h"

#include <cstdio>
#include <cstring>
#include <string>

#include "antenna_control.h"
#include "mdns.h"
#include "memory_monitor.h"

namespace {
esp_event_handler_t s_handler = nullptr;
int s_relay_changes = 0;
int s_relay = 0;
bool s_state = false;
int s_failures = 0;

void check(bool good, const char *what) {
    if (good) return;
    std::printf("FAILED: %s\n", what);
    s_failures++;
}

// The first len bytes are the message, the rest is left of an earlier one
void receive(const std::string &buffer, size_t len) {
    esp_websocket_event_data_t data = {.data_ptr = buffer.c_str(), .data_len = static_cast<int>(len), .op_code = 1};
    s_handler(nullptr, nullptr, WEBSOCKET_EVENT_DATA, &data);
}
void receive(const std::string &message) { receive(message, message.size()); }

void test_relay_events() {
    receive(R"({"type":"event","event":"relay_state_changed","data":{"relay":3,"state":true}})");
    check(s_relay_changes == 1 && s_relay == 3 && s_state, "a relay that switched on");
    receive(R"({"type": "event", "event": "relay_state_changed", "data": {"relay": 8, "state": false}})");
    check(s_relay_changes == 2 && s_relay == 8 && !s_state, "a relay that switched off");
}

void test_an_earlier_message_is_not_read() {
    const std::string now = R"({"type":"event","event":"frequency_changed","data":{}})";
    const std::string left = R"({"type":"event","event":"relay_state_changed","data":{"relay":5,"state":true}})";
    s_relay_changes = 0;
    receive(now + left, now.size());
    check(s_relay_changes == 0, "a relay is switched by what lies behind the message");
}
}  // namespace

int main() {
    if (websocket_client_init() != ESP_OK || websocket_client_start() != ESP_OK || s_handler == nullptr) return 1;
    test_relay_events();
    test_an_earlier_message_is_not_read();
    std::printf(s_failures == 0 ? "all good\n" : "%d failures\n", s_failures);
    return s_failures == 0 ? 0 : 1;
}

// ---- What the firmware has in place of these

esp_websocket_client_handle_t esp_websocket_client_init(const esp_websocket_client_config_t *) {
    static int client;
    return reinterpret_cast<esp_websocket_client_handle_t>(&client);
}
esp_err_t esp_websocket_register_events(esp_websocket_client_handle_t, int, esp_event_handler_t handler, void *) {
    s_handler = handler;
    return ESP_OK;
}
esp_err_t esp_websocket_client_start(esp_websocket_client_handle_t) { return ESP_OK; }
esp_err_t esp_websocket_client_stop(esp_websocket_client_handle_t) { return ESP_OK; }
esp_err_t esp_websocket_client_destroy(esp_websocket_client_handle_t) { return ESP_OK; }
int esp_websocket_client_send_text(esp_websocket_client_handle_t, const char *, int len, uint32_t) { return len; }

esp_err_t antenna_update_relay_from_server(uint8_t relay_id, bool state) {
    s_relay_changes++;
    s_relay = relay_id;
    s_state = state;
    return ESP_OK;
}
esp_err_t antenna_update_status_from_server(uint8_t, const uint8_t *, int) { return ESP_OK; }
esp_err_t antenna_set_name(uint8_t, const char *) { return ESP_OK; }
void antenna_publish_names(void) {}
esp_err_t antenna_save_names_to_nvs(void) { return ESP_OK; }
void hardware_health_report_ws_timeout(void) {}
esp_err_t mdns_init(void) { return ESP_OK; }
void mdns_free(void) {}
TickType_t xTaskGetTickCount() { return 1000; }

// The task that sends the antenna to the server, with a network that can take its time. Each time the task has nothing
// to do, the next step of the test runs.
#include "antenna_link.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

#include "freertos/idf_additions.h"
#include "radio/radio_subject_updater.h"
#include "radio/radio_subjects.h"
#include "websocket_client.h"

namespace {
uint32_t s_now = 5000;
StaticTask_t s_task;
void (*s_task_function)(void *) = nullptr;

bool s_connected = true, s_can_send = true;
std::function<void()> s_while_busy = [] {};  // While the task waits for the network
std::string s_switched;                      // The antennas that were sent
uint32_t s_longest_send_ms = 0;
int s_reconnections = 0, s_not_switched = 0;
int s_failures = 0;

void check(const char *what, const std::string &switched, int not_switched) {
    if (s_switched != switched || s_not_switched != not_switched) {
        std::printf("FAILED: %s: sent \"%s\", told %d times that nothing was switched\n", what, s_switched.c_str(), s_not_switched);
        s_failures++;
    }
    s_switched.clear();
    s_not_switched = 0;
}

struct Step {
    const char *what;
    std::function<void()> touch;
    const char *switched;
    int not_switched;
    bool task_is_woken = true;  // Or it asks for the status, as it does now and then
};

const std::vector<Step> kSteps = {
    {"the start", [] { antenna_link_allow_switching(true); }, "", 0},
    {"a touch", [] { antenna_link_select(3); }, "3", 0},
    {"two quick touches", [] { antenna_link_select(3); antenna_link_select(4); }, "4", 0},
    {"on air right after the touch", [] { antenna_link_select(3); antenna_link_allow_switching(false); }, "", 1},
    {"on air before the touch, not any more", [] { antenna_link_select(3); antenna_link_allow_switching(true); }, "3", 0},
    {"a touch while the network is slow", [] { s_while_busy = [] { antenna_link_select(5); s_now += 900; }; }, "5", 0, false},
    {"a touch while the network hangs", [] { s_while_busy = [] { antenna_link_select(6); s_now += 1000; }; }, "", 1, false},
    {"on air while the network is slow",
     [] { s_while_busy = [] { antenna_link_select(6); s_now += 100; antenna_link_allow_switching(false); }; }, "", 1, false},
    {"the server does not take it", [] { antenna_link_allow_switching(true); s_can_send = false; antenna_link_select(7); }, "", 1},
    {"the connection is lost, with another touch while it comes back",
     [] {
         s_connected = false;
         s_while_busy = [] { antenna_link_select(2); s_now += 200; };
         antenna_link_select(1);
     }, "", 2},
    {"the connection is back", [] { s_connected = s_can_send = true; antenna_link_select(1); }, "1", 0},
    {"the switch is not used any more", [] { antenna_link_select(1); antenna_link_set_enabled(false); }, "", 1},
};

void network_is_busy() { std::exchange(s_while_busy, [] {})(); }

[[noreturn]] void end() {
    if (s_reconnections != 1) std::printf("FAILED: %d new connections\n", s_reconnections);
    if (s_longest_send_ms > 1000) std::printf("FAILED: it may take %u ms to send\n", static_cast<unsigned>(s_longest_send_ms));
    const bool good = s_failures == 0 && s_reconnections == 1 && s_longest_send_ms <= 1000;
    if (good) std::printf("all good\n");
    std::exit(good ? 0 : 1);
}
}  // namespace

BaseType_t xTaskCreatePinnedToCoreWithCaps(void (*function)(void *), const char *, uint32_t, void *, UBaseType_t,
                                           TaskHandle_t *task, BaseType_t, uint32_t) {
    s_task_function = function;
    *task = &s_task;
    return pdPASS;
}
void xTaskNotifyGive(TaskHandle_t) {}
TickType_t xTaskGetTickCount() { return s_now; }

uint32_t ulTaskNotifyTake(int, TickType_t) {
    static size_t next = 0;
    if (next > 0) check(kSteps[next - 1].what, kSteps[next - 1].switched, kSteps[next - 1].not_switched);
    if (next == kSteps.size()) end();
    s_now += 10'000;
    kSteps[next].touch();
    return kSteps[next++].task_is_woken;
}

lv_subject_t radio_antenna_not_switched_subject;
bool radio_subject_set_int_async(lv_subject_t *subject, int32_t) {
    s_not_switched += subject == &radio_antenna_not_switched_subject;
    return true;
}

esp_err_t websocket_client_init(void) { return ESP_OK; }
esp_err_t websocket_client_start(void) { return ESP_OK; }
esp_err_t websocket_client_cleanup(void) { return ESP_OK; }
bool websocket_client_is_connected(void) { return s_connected; }
esp_err_t websocket_client_get_status(void) {
    network_is_busy();
    return ESP_OK;
}
esp_err_t websocket_client_trigger_reconnection(void) {
    s_reconnections++;
    network_is_busy();
    return ESP_OK;
}
esp_err_t websocket_client_select_antenna_default(uint8_t antenna, uint32_t timeout_ms) {
    s_longest_send_ms = std::max(s_longest_send_ms, timeout_ms);
    if (!s_can_send) return ESP_FAIL;
    s_switched += std::to_string(antenna);
    return ESP_OK;
}

int main() {
    antenna_link_init();
    antenna_link_set_enabled(true);
    antenna_link_set_network_up(true);
    s_task_function(nullptr);
}

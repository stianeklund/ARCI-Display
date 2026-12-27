#pragma once

#include <atomic>
#include <cstdint>

#include "client_ports.h"
#include "esp_err.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace rrc {

// Follows the address of the WiFi station, which main/wifi_init.cpp runs
class WifiWatch {
public:
    struct State {
        bool up = false;
        Ipv4 address{};
        uint32_t downs = 0;  // Times the address was lost, so that a short loss is not overlooked
    };

    // After the default event loop and the station exist. Changes wake `engine` with engine_event::kWifi
    esp_err_t start(TaskHandle_t engine);
    State read() const;

private:
    static void on_event(void *watch, esp_event_base_t base, int32_t id, void *data);
    void set_address(uint32_t address);

    TaskHandle_t engine_ = nullptr;
    std::atomic<uint32_t> address_{0};  // Network byte order, 0: none
    std::atomic<uint32_t> downs_{0};
};

}  // namespace rrc

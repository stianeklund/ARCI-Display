#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>

#include "client_ports.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "rrc_client_settings.h"

namespace rrc {

// Looks up the radio unit's name with lwIP's asynchronous resolver, in the TCP/IP task. The caller never waits.
// One lookup at a time, started and taken by the engine task.
class Resolver {
public:
    // The answer wakes `engine` with engine_event::kResolved
    void init(TaskHandle_t engine) { engine_ = engine; }

    // Ignored while a lookup is running: its answer comes
    void resolve(const char *host);

    struct Answer {
        std::array<char, kHostMax + 1> host{};  // The one it is for
        bool found = false;
        Ipv4 address{};
    };
    std::optional<Answer> take();

private:
    static void lookup(void *resolver);  // TCP/IP task
    void finish(uint32_t address);       // In network byte order, 0: not found

    TaskHandle_t engine_ = nullptr;
    std::array<char, kHostMax + 1> host_{};
    std::atomic<bool> busy_{false};
    std::atomic<bool> ready_{false};
    std::atomic<uint32_t> address_{0};
};

}  // namespace rrc

#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "client_ports.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"

namespace rrc {

class SettingsStore;

// Takes what the client tells out of the engine task: the status for any task to read, its changes as events, and
// the log lines through a queue to a task of low priority, because writing the log may take long. The settings store
// hears of the state and of PTT, which decide what may be changed and when it is written.
class StatusRelay final : public ClientListener {
public:
    explicit StatusRelay(SettingsStore &settings) : settings_(settings) {}
    StatusRelay(const StatusRelay &) = delete;
    StatusRelay &operator=(const StatusRelay &) = delete;

    esp_err_t start();

    // Engine task
    void status(const ConnectionStatus &status) override;
    void ptt(PttState state) override;  // A line of its own tag, RRC_TX, with the log's time
    void log(const char *text) override;

    // Any task
    ConnectionStatus read() const;
    TaskHandle_t task() const { return task_; }
    uint32_t log_drops() const { return log_drops_.load(std::memory_order_relaxed); }
    uint32_t event_drops() const { return event_drops_.load(std::memory_order_relaxed); }

private:
    static constexpr size_t kQueueBytes = 2048;
    static constexpr size_t kMaxLine = 200;  // OpenRRC's log lines are shorter
    static constexpr uint32_t kStackBytes = 3072;

    enum class Tag : uint8_t { kClient, kTransmit };

    void queue_line(Tag tag, const char *text);
    static void task_entry(void *relay);
    void run();

    SettingsStore &settings_;
    // State, reason, last error and the coding's kHz, a byte each, read together
    std::atomic<uint32_t> status_{0};
    ClientState logged_state_ = ClientState::kIdle;  // Engine task
    ClientReason logged_reason_ = ClientReason::kNone;
    std::atomic<uint32_t> log_drops_{0};
    std::atomic<uint32_t> event_drops_{0};
    TaskHandle_t task_ = nullptr;
    RingbufHandle_t queue_ = nullptr;
    StaticRingbuffer_t queue_memory_{};
    uint8_t *queue_bytes_ = nullptr;  // In PSRAM
    StaticTask_t task_memory_{};
    StackType_t *stack_ = nullptr;  // In PSRAM: the task only writes the log
};

}  // namespace rrc

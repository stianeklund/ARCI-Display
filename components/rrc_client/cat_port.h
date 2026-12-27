#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <span>

#include "driver/uart.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/ringbuf.h"
#include "freertos/task.h"

namespace rrc {

// The serial port for ARCI's radio side. A task sleeps on the driver's event queue and queues what comes for the
// engine task, which is the only caller of the other functions.
class CatPort {
public:
    struct Config {
        int uart = 2;
        int tx_pin = 4;
        int rx_pin = 5;
        int baud = 115200;
    };

    struct Chunk {
        std::span<const uint8_t> data;
        void *item = nullptr;  // Of the queue
    };

    CatPort() = default;
    CatPort(const CatPort &) = delete;
    CatPort &operator=(const CatPort &) = delete;

    // Wakes `engine` with engine_event::kCat
    esp_err_t start(const Config &config, TaskHandle_t engine);

    // Never waits: what does not fit into the driver's buffer is dropped and counted
    void write(std::span<const uint8_t> data);

    // The oldest bytes from the port, false if there are none. Each chunk taken is given back
    bool take(Chunk &chunk);
    void give_back(const Chunk &chunk);

    TaskHandle_t task() const { return task_; }
    uint32_t rx_overflows() const { return rx_overflows_.load(std::memory_order_relaxed); }
    uint32_t tx_drops() const { return tx_drops_.load(std::memory_order_relaxed); }

private:
    static constexpr int kRxBytes = 1024;
    static constexpr int kTxBytes = 2048;
    static constexpr int kEvents = 16;
    static constexpr size_t kChunk = 64;
    static constexpr size_t kQueueBytes = 2048;
    static constexpr uint32_t kStackBytes = 3072;

    static void task_entry(void *port);
    void run();
    void read_all();

    uart_port_t uart_ = UART_NUM_2;
    TaskHandle_t engine_ = nullptr;
    TaskHandle_t task_ = nullptr;
    QueueHandle_t events_ = nullptr;
    std::atomic<uint32_t> rx_overflows_{0};
    std::atomic<uint32_t> tx_drops_{0};
    RingbufHandle_t queue_ = nullptr;
    StaticRingbuffer_t queue_memory_{};
    alignas(4) std::array<uint8_t, kQueueBytes> queue_bytes_{};
    StaticTask_t task_memory_{};
    StackType_t stack_[kStackBytes]{};
};

}  // namespace rrc

#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <span>

#include "client_ports.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/ringbuf.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "resolver.h"

namespace rrc {

// The UDP sockets of the client. They stay bound, also while WiFi is away, until rebind(). A receive task sleeps in
// select() and queues what comes for the engine task, which is the only caller of the other functions.
class NetworkPort final : public Network {
public:
    struct Ports {
        uint16_t sip = 0;
        uint16_t audio = 0;
        uint16_t data = 0;
    };

    struct Datagram {
        SocketKind kind{};
        Ipv4 source{};
        uint16_t source_port = 0;
        std::span<const uint8_t> data;
        void *item = nullptr;  // Of the queue
    };

    NetworkPort() = default;
    NetworkPort(const NetworkPort &) = delete;
    NetworkPort &operator=(const NetworkPort &) = delete;

    // Binds the sockets and starts the receive task, which wakes `engine` with engine_event::kDatagram
    esp_err_t start(const Ports &ports, TaskHandle_t engine);
    // Binds to other ports, for another profile; nothing happens with the same ones. The receive task does it, and
    // the caller waits for it. False if it could not: the ports before then stay
    bool rebind(const Ports &ports);

    // Datagrams of a socket that is not open are dropped
    bool open(SocketKind kind, uint16_t local_port, uint8_t tos) override;
    void close(SocketKind kind) override;
    bool send(SocketKind kind, const Ipv4 &address, uint16_t port, std::span<const uint8_t> data) override;
    void resolve(const char *host) override { resolver_.resolve(host); }

    // The oldest datagram, false if there is none. Each one taken is given back
    bool take(Datagram &datagram);
    void give_back(const Datagram &datagram);

    Resolver &resolver() { return resolver_; }
    TaskHandle_t task() const { return task_; }

    uint32_t overflows() const { return overflows_.load(std::memory_order_relaxed); }  // Queue full
    uint32_t refused() const { return refused_.load(std::memory_order_relaxed); }      // Too long, or a read error
    uint32_t send_errors() const { return send_errors_.load(std::memory_order_relaxed); }

private:
    // The largest datagram OpenRRC takes: a SIP message
    static constexpr size_t kMaxDatagram = 1472;
    // Half a second of audio frames, or five of the largest SIP messages
    static constexpr size_t kQueueBytes = 8192;
    static constexpr uint32_t kStackBytes = 2560;

    struct Header {
        SocketKind kind;
        Ipv4 source;
        uint16_t source_port;
    };

    using PortSet = std::array<uint16_t, kSocketKinds>;

    static void task_entry(void *port);
    void run();
    bool bind_all(const PortSet &ports);
    void close_all();
    void receive(SocketKind kind);

    Resolver resolver_;
    TaskHandle_t engine_ = nullptr;
    TaskHandle_t task_ = nullptr;
    std::array<int, kSocketKinds> sockets_{-1, -1, -1};
    PortSet ports_{};
    PortSet wanted_{};  // Of rebind()
    std::atomic<bool> rebind_{false};
    SemaphoreHandle_t rebound_ = nullptr;
    StaticSemaphore_t rebound_memory_{};
    std::array<std::atomic<bool>, kSocketKinds> open_{};
    std::atomic<uint32_t> overflows_{0};
    std::atomic<uint32_t> refused_{0};
    std::atomic<uint32_t> send_errors_{0};
    std::array<uint8_t, kMaxDatagram + 1> received_{};  // One byte more shows a datagram that is too long
    RingbufHandle_t queue_ = nullptr;
    StaticRingbuffer_t queue_memory_{};
    alignas(4) std::array<uint8_t, kQueueBytes> queue_bytes_{};
    StaticTask_t task_memory_{};
    StackType_t stack_[kStackBytes]{};
};

}  // namespace rrc

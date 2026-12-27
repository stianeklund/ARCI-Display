#include "network_port.h"

#include <algorithm>
#include <cerrno>
#include <cstring>

#include "engine_events.h"
#include "esp_check.h"
#include "lwip/sockets.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_NET";

constexpr BaseType_t kCore = 0;
// As the engine, below lwIP: lwIP keeps only a few datagrams of a socket, so they are taken out at once
constexpr UBaseType_t kPriority = 17;
constexpr TickType_t kErrorPause = pdMS_TO_TICKS(100);

sockaddr_in socket_address(uint32_t address, uint16_t port) {
    sockaddr_in result = {};
    result.sin_family = AF_INET;
    result.sin_addr.s_addr = address;
    result.sin_port = htons(port);
    return result;
}

size_t index_of(SocketKind kind) {
    return static_cast<size_t>(kind);
}

}  // namespace

esp_err_t NetworkPort::start(const Ports &ports, TaskHandle_t engine) {
    engine_ = engine;
    resolver_.init(engine);
    ports_ = {ports.sip, ports.audio, ports.data};
    static_assert(static_cast<size_t>(SocketKind::kSip) == 0 && static_cast<size_t>(SocketKind::kRtp) == 1 &&
                  static_cast<size_t>(SocketKind::kRadio) == 2);
    queue_ = xRingbufferCreateStatic(queue_bytes_.size(), RINGBUF_TYPE_NOSPLIT, queue_bytes_.data(), &queue_memory_);

    for (size_t i = 0; i < kSocketKinds; ++i) {
        sockets_[i] = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        ESP_RETURN_ON_FALSE(sockets_[i] >= 0, ESP_FAIL, TAG, "No socket: errno %d", errno);
        const sockaddr_in any = socket_address(htonl(INADDR_ANY), ports_[i]);
        ESP_RETURN_ON_FALSE(bind(sockets_[i], reinterpret_cast<const sockaddr *>(&any), sizeof any) == 0, ESP_FAIL,
                            TAG, "UDP port %u not free: errno %d", ports_[i], errno);
    }

    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_receive", kStackBytes, this, kPriority, stack_,
                                          &task_memory_, kCore);
    return ESP_OK;
}

bool NetworkPort::open(SocketKind kind, uint16_t local_port, uint8_t tos) {
    const size_t i = index_of(kind);
    if (local_port != ports_[i]) {
        return false;
    }
    const int value = tos;
    // Without the marking the datagrams still go out
    (void)setsockopt(sockets_[i], IPPROTO_IP, IP_TOS, &value, sizeof value);
    open_[i].store(true, std::memory_order_relaxed);
    return true;
}

void NetworkPort::close(SocketKind kind) {
    open_[index_of(kind)].store(false, std::memory_order_relaxed);
}

bool NetworkPort::send(SocketKind kind, const Ipv4 &address, uint16_t port, std::span<const uint8_t> data) {
    uint32_t to = 0;
    std::memcpy(&to, address.data(), address.size());
    const sockaddr_in destination = socket_address(to, port);
    const ssize_t sent = sendto(sockets_[index_of(kind)], data.data(), data.size(), MSG_DONTWAIT,
                                reinterpret_cast<const sockaddr *>(&destination), sizeof destination);
    if (sent != static_cast<ssize_t>(data.size())) {
        send_errors_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }
    return true;
}

void NetworkPort::task_entry(void *port) {
    static_cast<NetworkPort *>(port)->run();
}

void NetworkPort::run() {
    const int highest = *std::max_element(sockets_.begin(), sockets_.end());
    while (true) {
        fd_set readable;
        FD_ZERO(&readable);
        for (const int socket : sockets_) {
            FD_SET(socket, &readable);
        }
        // No time limit: nothing to do until a datagram comes
        if (select(highest + 1, &readable, nullptr, nullptr, nullptr) < 0) {
            refused_.fetch_add(1, std::memory_order_relaxed);
            vTaskDelay(kErrorPause);  // So that a lasting error does not take the CPU
            continue;
        }
        for (size_t i = 0; i < kSocketKinds; ++i) {
            if (FD_ISSET(sockets_[i], &readable)) {
                receive(static_cast<SocketKind>(i));
            }
        }
    }
}

// Everything that waits at one socket
void NetworkPort::receive(SocketKind kind) {
    const size_t i = index_of(kind);
    bool queued = false;
    while (true) {
        sockaddr_in source = {};
        socklen_t source_length = sizeof source;
        const ssize_t length = recvfrom(sockets_[i], received_.data(), received_.size(), MSG_DONTWAIT,
                                        reinterpret_cast<sockaddr *>(&source), &source_length);
        if (length < 0) {
            if (errno != EWOULDBLOCK && errno != EAGAIN) {
                refused_.fetch_add(1, std::memory_order_relaxed);
                vTaskDelay(kErrorPause);
            }
            break;
        }
        if (!open_[i].load(std::memory_order_relaxed)) {
            continue;
        }
        if (static_cast<size_t>(length) > kMaxDatagram) {
            refused_.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        void *item = nullptr;
        if (xRingbufferSendAcquire(queue_, &item, sizeof(Header) + length, 0) != pdTRUE) {
            overflows_.fetch_add(1, std::memory_order_relaxed);
            continue;
        }
        Header header = {.kind = kind, .source = {}, .source_port = ntohs(source.sin_port)};
        std::memcpy(header.source.data(), &source.sin_addr.s_addr, header.source.size());
        auto *bytes = static_cast<uint8_t *>(item);
        std::memcpy(bytes, &header, sizeof header);
        std::memcpy(bytes + sizeof header, received_.data(), length);
        xRingbufferSendComplete(queue_, item);
        queued = true;
    }
    if (queued) {
        notify_engine(engine_, engine_event::kDatagram);
    }
}

bool NetworkPort::take(Datagram &datagram) {
    size_t size = 0;
    void *item = xRingbufferReceive(queue_, &size, 0);
    if (item == nullptr) {
        return false;
    }
    Header header;
    std::memcpy(&header, item, sizeof header);
    datagram = {.kind = header.kind,
                .source = header.source,
                .source_port = header.source_port,
                .data = {static_cast<const uint8_t *>(item) + sizeof header, size - sizeof header},
                .item = item};
    return true;
}

void NetworkPort::give_back(const Datagram &datagram) {
    vRingbufferReturnItem(queue_, datagram.item);
}

}  // namespace rrc

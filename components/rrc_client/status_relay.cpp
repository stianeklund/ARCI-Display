#include "status_relay.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_log.h"
#include "rrc_client.h"

ESP_EVENT_DEFINE_BASE(RRC_CLIENT_EVENT);

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CLIENT";

constexpr BaseType_t kCore = 0;
constexpr UBaseType_t kPriority = 2;

}  // namespace

esp_err_t StatusRelay::start() {
    queue_ = xRingbufferCreateStatic(queue_bytes_.size(), RINGBUF_TYPE_NOSPLIT, queue_bytes_.data(), &queue_memory_);
    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_log", kStackBytes, this, kPriority, stack_, &task_memory_,
                                          kCore);
    return ESP_OK;
}

void StatusRelay::status(ClientState state, ClientReason reason) {
    status_.store(static_cast<uint16_t>(static_cast<uint16_t>(state) << 8 | static_cast<uint16_t>(reason)));
    const ConnectionStatus status = {.state = state, .reason = reason};
    // Without waiting. A listener that misses one reads the status at its next
    if (esp_event_post(RRC_CLIENT_EVENT, RRC_CLIENT_EVENT_STATUS, &status, sizeof status, 0) != ESP_OK) {
        event_drops_.fetch_add(1, std::memory_order_relaxed);
    }
    std::array<char, 64> line;
    std::snprintf(line.data(), line.size(), "state: %s, reason: %s", to_text(state), to_text(reason));
    log(line.data());
}

void StatusRelay::log(const char *text) {
    const size_t length = std::min(std::strlen(text), kMaxLine);
    if (xRingbufferSend(queue_, text, length, 0) != pdTRUE) {
        log_drops_.fetch_add(1, std::memory_order_relaxed);
    }
}

ConnectionStatus StatusRelay::read() const {
    const uint16_t status = status_.load();
    return {.state = static_cast<ClientState>(status >> 8), .reason = static_cast<ClientReason>(status & 0xff)};
}

void StatusRelay::task_entry(void *relay) {
    static_cast<StatusRelay *>(relay)->run();
}

void StatusRelay::run() {
    while (true) {
        size_t length = 0;
        void *item = xRingbufferReceive(queue_, &length, portMAX_DELAY);
        if (item != nullptr) {
            ESP_LOGI(TAG, "%.*s", static_cast<int>(length), static_cast<const char *>(item));
            vRingbufferReturnItem(queue_, item);
        }
    }
}

}  // namespace rrc

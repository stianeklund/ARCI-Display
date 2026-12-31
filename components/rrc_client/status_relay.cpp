#include "status_relay.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "esp_check.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "rrc_client.h"
#include "settings_store.h"

ESP_EVENT_DEFINE_BASE(RRC_CLIENT_EVENT);

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CLIENT";
constexpr const char *kTransmitTag = "RRC_TX";

constexpr BaseType_t kCore = 0;
constexpr UBaseType_t kPriority = 2;

uint32_t packed(const ConnectionStatus &status) {
    return static_cast<uint32_t>(status.state) | static_cast<uint32_t>(status.reason) << 8 |
           static_cast<uint32_t>(status.last_error) << 16 | status.coding_rate_hz / 1000 << 24;
}

}  // namespace

esp_err_t StatusRelay::start() {
    queue_bytes_ = static_cast<uint8_t *>(heap_caps_malloc(kQueueBytes, MALLOC_CAP_SPIRAM));
    stack_ = static_cast<StackType_t *>(heap_caps_malloc(kStackBytes, MALLOC_CAP_SPIRAM));
    ESP_RETURN_ON_FALSE(queue_bytes_ != nullptr && stack_ != nullptr, ESP_ERR_NO_MEM, TAG, "No memory for the log");
    queue_ = xRingbufferCreateStatic(kQueueBytes, RINGBUF_TYPE_NOSPLIT, queue_bytes_, &queue_memory_);
    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_log", kStackBytes, this, kPriority, stack_, &task_memory_,
                                          kCore);
    return ESP_OK;
}

void StatusRelay::status(const ConnectionStatus &status) {
    settings_.client_state(status.state);
    status_.store(packed(status));
    // Without waiting. A listener that misses one reads the status at its next
    if (esp_event_post(RRC_CLIENT_EVENT, RRC_CLIENT_EVENT_STATUS, &status, sizeof status, 0) != ESP_OK) {
        event_drops_.fetch_add(1, std::memory_order_relaxed);
    }
    if (status.state == logged_state_ && status.reason == logged_reason_) {
        return;
    }
    logged_state_ = status.state;
    logged_reason_ = status.reason;
    std::array<char, 64> line;
    std::snprintf(line.data(), line.size(), "state: %s, reason: %s", to_text(status.state), to_text(status.reason));
    log(line.data());
}

void StatusRelay::ptt(PttState state) {
    settings_.transmitting(state.on());
    std::array<char, 48> line;
    std::snprintf(line.data(), line.size(), "PTT %s", to_text(state));
    queue_line(Tag::kTransmit, line.data());
}

void StatusRelay::log(const char *text) {
    queue_line(Tag::kClient, text);
}

// An item of the queue is the tag's number and the text
void StatusRelay::queue_line(Tag tag, const char *text) {
    std::array<char, 1 + kMaxLine> item;
    item[0] = static_cast<char>(tag);
    const size_t length = std::min(std::strlen(text), kMaxLine);
    std::memcpy(item.data() + 1, text, length);
    if (xRingbufferSend(queue_, item.data(), 1 + length, 0) != pdTRUE) {
        log_drops_.fetch_add(1, std::memory_order_relaxed);
    }
}

ConnectionStatus StatusRelay::read() const {
    const uint32_t status = status_.load();
    return {.state = static_cast<ClientState>(status & 0xff),
            .reason = static_cast<ClientReason>(status >> 8 & 0xff),
            .last_error = static_cast<ClientReason>(status >> 16 & 0xff),
            .coding_rate_hz = (status >> 24) * 1000};
}

void StatusRelay::task_entry(void *relay) {
    static_cast<StatusRelay *>(relay)->run();
}

void StatusRelay::run() {
    while (true) {
        size_t length = 0;
        void *item = xRingbufferReceive(queue_, &length, portMAX_DELAY);
        if (item != nullptr) {
            const char *bytes = static_cast<const char *>(item);
            const bool transmit = static_cast<Tag>(bytes[0]) == Tag::kTransmit;
            ESP_LOGI(transmit ? kTransmitTag : TAG, "%.*s", static_cast<int>(length - 1), bytes + 1);
            vRingbufferReturnItem(queue_, item);
        }
    }
}

}  // namespace rrc

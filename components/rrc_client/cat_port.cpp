#include "cat_port.h"

#include <algorithm>

#include "driver/gpio.h"
#include "engine_events.h"
#include "esp_check.h"
#include "esp_heap_caps.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_CAT";

constexpr BaseType_t kCore = 0;
constexpr UBaseType_t kPriority = 10;

}  // namespace

esp_err_t CatPort::start(const Config &config, TaskHandle_t engine) {
    engine_ = engine;
    uart_ = static_cast<uart_port_t>(config.uart);
    ESP_RETURN_ON_FALSE(!uart_is_driver_installed(uart_), ESP_ERR_INVALID_STATE, TAG, "UART%d is in use",
                        config.uart);
    queue_bytes_ = static_cast<uint8_t *>(heap_caps_malloc(kQueueBytes, MALLOC_CAP_SPIRAM));
    ESP_RETURN_ON_FALSE(queue_bytes_ != nullptr, ESP_ERR_NO_MEM, TAG, "No memory for the queue");
    queue_ = xRingbufferCreateStatic(kQueueBytes, RINGBUF_TYPE_NOSPLIT, queue_bytes_, &queue_memory_);

    uart_config_t uart = {};
    uart.baud_rate = config.baud;
    uart.data_bits = UART_DATA_8_BITS;
    uart.parity = UART_PARITY_DISABLE;
    uart.stop_bits = UART_STOP_BITS_1;
    uart.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    uart.source_clk = UART_SCLK_DEFAULT;
    ESP_RETURN_ON_ERROR(uart_driver_install(uart_, kRxBytes, kTxBytes, kEvents, &events_, 0), TAG, "UART driver");
    ESP_RETURN_ON_ERROR(uart_param_config(uart_, &uart), TAG, "UART settings");
    // An open input must not read as noise, nor its rise as a character
    ESP_RETURN_ON_ERROR(gpio_pullup_en(static_cast<gpio_num_t>(config.rx_pin)), TAG, "RX pull-up");
    ESP_RETURN_ON_ERROR(uart_set_pin(uart_, config.tx_pin, config.rx_pin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE),
                        TAG, "UART pins");
    ESP_RETURN_ON_ERROR(uart_flush_input(uart_), TAG, "UART input");

    task_ = xTaskCreateStaticPinnedToCore(task_entry, "rrc_cat", kStackBytes, this, kPriority, stack_, &task_memory_,
                                          kCore);
    return ESP_OK;
}

void CatPort::task_entry(void *port) {
    static_cast<CatPort *>(port)->run();
}

void CatPort::run() {
    uart_event_t event;
    while (true) {
        if (xQueueReceive(events_, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        switch (event.type) {
        case UART_DATA:
            read_all();
            break;
        case UART_FIFO_OVF:
        case UART_BUFFER_FULL:
            // Bytes are lost. The commands they belonged to are refused further on
            rx_overflows_.fetch_add(1, std::memory_order_relaxed);
            ESP_ERROR_CHECK_WITHOUT_ABORT(uart_flush_input(uart_));
            xQueueReset(events_);
            break;
        default:
            break;
        }
    }
}

void CatPort::read_all() {
    std::array<uint8_t, kChunk> bytes;
    bool queued = false;
    size_t waiting = 0;
    while (uart_get_buffered_data_len(uart_, &waiting) == ESP_OK && waiting > 0) {
        const int length = uart_read_bytes(uart_, bytes.data(), std::min(waiting, bytes.size()), 0);
        if (length <= 0) {
            break;
        }
        if (xRingbufferSend(queue_, bytes.data(), length, 0) == pdTRUE) {
            queued = true;
        } else {
            rx_overflows_.fetch_add(1, std::memory_order_relaxed);
        }
    }
    if (queued) {
        notify_engine(engine_, engine_event::kCat);
    }
}

void CatPort::write(std::span<const uint8_t> data) {
    size_t free = 0;
    if (uart_get_tx_buffer_free_size(uart_, &free) != ESP_OK || free < data.size()) {
        tx_drops_.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    uart_write_bytes(uart_, data.data(), data.size());
}

bool CatPort::take(Chunk &chunk) {
    size_t size = 0;
    void *item = xRingbufferReceive(queue_, &size, 0);
    if (item == nullptr) {
        return false;
    }
    chunk = {.data = {static_cast<const uint8_t *>(item), size}, .item = item};
    return true;
}

void CatPort::give_back(const Chunk &chunk) {
    vRingbufferReturnItem(queue_, chunk.item);
}

}  // namespace rrc

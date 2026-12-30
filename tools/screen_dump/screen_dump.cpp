// Writes the screen to the log as a picture, for a test build only. README.md in this folder tells how it is used.
// ESP32-P4 with the 1280x720 display
#include "screen_dump.h"

#include <algorithm>
#include <cstdint>

#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "sdkconfig.h"
#if CONFIG_RRC_CLIENT
#include "sound_scope.h"
#endif

namespace screen_dump {
namespace {

constexpr const char *TAG = "screen_dump";
constexpr int kPanelWidth = 720;  // The panel stands upright, the picture lies turned in its memory
constexpr int kPanelHeight = 1280;

struct Dump {
    esp_lcd_panel_handle_t panel;
    int step;
    int width, height;
    uint16_t *pixels;
};
Dump dump;

// Several short lines for each row, so that other log lines find room and a lost one costs little
void print_task(void *) {
    constexpr size_t kPiece = 135;  // Bytes of a line, a multiple of 3
    constexpr char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    esp_log_write(ESP_LOG_INFO, TAG, "SCREENDUMP BEGIN width=%d height=%d\n", dump.width, dump.height);
    const size_t row_bytes = dump.width * sizeof(uint16_t);
    char text[kPiece / 3 * 4 + 1];
    for (int y = 0; y < dump.height; ++y) {
        const auto *row = reinterpret_cast<const uint8_t *>(dump.pixels + y * dump.width);
        for (size_t at = 0; at < row_bytes; at += kPiece) {
            const size_t count = std::min(kPiece, row_bytes - at);
            char *out = text;
            for (size_t i = 0; i < count; i += 3) {
                const uint8_t *in = row + at + i;
                const size_t left = count - i;
                const uint32_t bits = in[0] << 16 | (left > 1 ? in[1] << 8 : 0) | (left > 2 ? in[2] : 0);
                *out++ = kDigits[bits >> 18];
                *out++ = kDigits[bits >> 12 & 63];
                *out++ = left > 1 ? kDigits[bits >> 6 & 63] : '=';
                *out++ = left > 2 ? kDigits[bits & 63] : '=';
            }
            *out = '\0';
            esp_log_write(ESP_LOG_INFO, TAG, "SCREENDUMP %d %s\n", y, text);
            vTaskDelay(pdMS_TO_TICKS(5));
        }
    }
    esp_log_write(ESP_LOG_INFO, TAG, "SCREENDUMP END\n");
    heap_caps_free(dump.pixels);
    dump.pixels = nullptr;
    vTaskDelete(nullptr);
}

// In the LVGL task, so nothing is drawn while the picture is copied
void take(lv_timer_t *) {
    if (dump.pixels != nullptr) {
        ESP_LOGW(TAG, "The last picture is still being written");
        return;
    }
    void *memory = nullptr;
    if (esp_lcd_dpi_panel_get_frame_buffer(dump.panel, 1, &memory) != ESP_OK) {
        ESP_LOGE(TAG, "No frame buffer");
        return;
    }
    dump.pixels = static_cast<uint16_t *>(
        heap_caps_malloc(size_t(dump.width) * dump.height * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
    if (dump.pixels == nullptr) {
        ESP_LOGE(TAG, "No memory for the picture");
        return;
    }
#if CONFIG_RRC_CLIENT
    sound_scope::pause();  // The waterfall goes past LVGL
#endif
    const auto *frame = static_cast<const uint16_t *>(memory);
    for (int x = 0; x < dump.width; ++x) {
        const uint16_t *line = frame + size_t(x) * dump.step * kPanelWidth;
        for (int y = 0; y < dump.height; ++y) {
            dump.pixels[y * dump.width + x] = line[kPanelWidth - 1 - y * dump.step];
        }
    }
    if (xTaskCreatePinnedToCore(print_task, "screen_dump", 4096, nullptr, 1, nullptr, 0) != pdPASS) {
        heap_caps_free(dump.pixels);
        dump.pixels = nullptr;
    }
}

}  // namespace

void start(esp_lcd_panel_handle_t panel, uint32_t after_ms, int step, int times) {
    dump = {.panel = panel, .step = step, .width = kPanelHeight / step, .height = kPanelWidth / step, .pixels = nullptr};
    lv_timer_set_repeat_count(lv_timer_create(take, after_ms, nullptr), times);
}

}  // namespace screen_dump

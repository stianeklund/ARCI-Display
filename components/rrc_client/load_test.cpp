// The usual figure from the idle tasks' run time counts interrupts during idle as idle. Here a task just above idle
// runs a loop of known length once a second: all that makes it take longer is load, interrupts too.
#include "load_test.h"

#include <cinttypes>

#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "load_math.h"

namespace rrc {
namespace {

constexpr const char *TAG = "RRC_LOAD";

constexpr UBaseType_t kPriority = tskIDLE_PRIORITY + 1;
constexpr uint32_t kStackBytes = 4096;
constexpr uint32_t kRunUs = 20'000;
constexpr uint32_t kCalibrationIterations = 30'000;  // About 0.1 ms with interrupts off
constexpr unsigned kCalibrationRuns = 20;
constexpr TickType_t kPeriod = pdMS_TO_TICKS(1000);
constexpr uint32_t kSamplesPerReport = 10;

// Registers only, so that neither cache nor bus changes how long it takes
IRAM_ATTR __attribute__((noinline)) void spin(uint32_t iterations) {
    asm volatile("1: addi %0, %0, -1\n bnez %0, 1b" : "+r"(iterations));
}

// The loop's length on an undisturbed core: the best of several short runs
uint32_t calibrate() {
    portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
    uint32_t best = UINT32_MAX;
    for (unsigned run = 0; run < kCalibrationRuns; ++run) {
        portENTER_CRITICAL(&mux);
        const uint32_t start = esp_cpu_get_cycle_count();
        spin(kCalibrationIterations);
        const uint32_t cycles = esp_cpu_get_cycle_count() - start;
        portEXIT_CRITICAL(&mux);
        best = std::min(best, cycles);
    }
    return loop_iterations(kCalibrationIterations, best, esp_rom_get_cpu_ticks_per_us(), kRunUs);
}

void load_task(void *) {
    const int core = xPortGetCoreID();
    const uint32_t iterations = calibrate();
    LoadSummary summary;
    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        vTaskDelayUntil(&last_wake, kPeriod);
        const int64_t start = esp_timer_get_time();
        spin(iterations);
        summary.add(load_per_mille(kRunUs, static_cast<uint32_t>(esp_timer_get_time() - start)));
        if (summary.count() == kSamplesPerReport) {
            const LoadSummary::Result load = summary.take();
            ESP_LOGI(TAG, "core=%d mean=%" PRIu32 " max=%" PRIu32 " (percent x10)", core, load.mean, load.max);
        }
    }
}

StaticTask_t task_memory[portNUM_PROCESSORS];
StackType_t stacks[portNUM_PROCESSORS][kStackBytes];

}  // namespace

void load_test_start() {
    for (BaseType_t core = 0; core < portNUM_PROCESSORS; ++core) {
        xTaskCreateStaticPinnedToCore(load_task, "rrc_load", kStackBytes, nullptr, kPriority, stacks[core],
                                      &task_memory[core], core);
    }
}

}  // namespace rrc

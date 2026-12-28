#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

#include "board_audio.h"
#include "client_settings.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "settings_book.h"
#include "write_delay.h"

namespace rrc {

// The settings of the client, in an NVS namespace of its own. The book has the values and the rules; this adds the
// lock, the flash and who is told of a change.
//
// Writing the flash stops tasks, so a task of low priority writes, when WriteDelay says so. It sleeps until a setting
// changes or PTT and keying start or end.
class SettingsStore {
public:
    // What the radio tells with rrc_client_set_cw(), not stored
    struct Cw {
        uint8_t speed_wpm;
        uint16_t pitch_hz;
    };

    SettingsStore(const SettingsData &defaults, Cw cw);
    SettingsStore(const SettingsStore &) = delete;
    SettingsStore &operator=(const SettingsStore &) = delete;

    // Once, before the others: what the flash holds over the defaults. Never fails: without the flash the defaults hold
    // and nothing is kept
    void load();
    // Starts the writer, which also hands a new microphone gain to the open `codec`
    void start(board_audio::Codec &codec);
    // The engine task is then woken with engine_event::kSettings at each change of what holds at once
    void attach(TaskHandle_t engine) { engine_.store(engine); }

    // Any task
    CommonSettings common() const;
    Cw cw() const;
    Profile read_profile(size_t index) const;  // index < kProfiles
    bool profile_set() const;
    bool fill(ClientSettings &settings) const;
    // ESP_ERR_INVALID_ARG for a value that is not taken
    esp_err_t set(Setting setting, int value);
    // These two: ESP_ERR_INVALID_STATE while the connection is wanted or up
    esp_err_t write_profile(size_t index, const ProfileUpdate &update);
    esp_err_t select_profile(size_t index);
    // Speed 4 to 60 as the radio has it, limited to the keyer's 10 to 40; pitch 300 to 1200
    esp_err_t set_cw(uint8_t speed_wpm, uint16_t pitch_hz);
    void connect_requested();

    // Engine task
    void connect_done();
    void client_state(ClientState state);
    void keying(bool on);
    void transmitting(bool on);

private:
    static constexpr uint32_t kStackBytes = 4096;  // Internal RAM, as writing the flash needs
    static constexpr size_t kReadMax = 256;        // Room for a later version's blob

    static void task_entry(void *store);
    void run();
    void write(WriteDelay &delay);
    bool busy() const { return keying_.load() || transmitting_.load(); }
    void wake_writer(uint32_t bits);
    void wake_engine();

    mutable StaticSemaphore_t mutex_memory_{};
    SemaphoreHandle_t mutex_ = nullptr;
    // Under the mutex
    SettingsBook book_;
    ClientState state_ = ClientState::kIdle;

    nvs_handle_t nvs_ = 0;  // 0: no flash
    board_audio::Codec *codec_ = nullptr;
    std::atomic<uint32_t> cw_;  // Speed in the upper half, pitch in the lower: read together
    std::atomic<bool> keying_{false};
    std::atomic<bool> transmitting_{false};
    std::atomic<TaskHandle_t> engine_{nullptr};
    std::atomic<TaskHandle_t> writer_{nullptr};
    StaticTask_t task_memory_{};
    StackType_t stack_[kStackBytes]{};
};

}  // namespace rrc

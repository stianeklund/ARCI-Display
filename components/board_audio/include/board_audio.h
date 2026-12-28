#pragma once

#include <atomic>

#include "audio_codec_ctrl_if.h"
#include "audio_codec_data_if.h"
#include "audio_codec_if.h"
#include "board_audio_format.h"
#include "driver/i2c_master.h"
#include "driver/i2s_common.h"
#include "esp_codec_dev.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace board_audio {

// Blocks of sound queued before the speaker. This is most of the delay from a key to its sidetone:
//   0 to 1 ms  until the keyer's tick sees the contact (from rest the tick runs at once)
//   0 to 2 ms  until the next block is rendered
//   4 ms       until that block is played: kSpeakerLeadBlocks * 2 ms
// So 4 to 7 ms, plus the codec's filter and the FIFOs of I2S and DMA. With a lead of 1 block, a writer that is 2 ms
// late is already heard.
constexpr uint32_t kSpeakerLeadBlocks = 2;

// ES8311 and speaker amplifier: full duplex, mono, one task reads and writes blocks
class Codec {
public:
    Codec() = default;
    ~Codec() { close(); }
    Codec(const Codec &) = delete;
    Codec &operator=(const Codec &) = delete;

    // The amplifier stays off. Nothing is left open after a failure. The codec takes the microphone gain in steps of
    // 6 dB, 0 to 42. Its speaker volume stays at 0 dB: whoever fills the blocks sets the levels.
    esp_err_t open(i2c_master_bus_handle_t i2c_bus, int mic_gain_db);
    void close();
    // From any task, while the blocks run. Takes as long as the I2C writes do
    esp_err_t set_mic_gain(int db);

    // Call from the task that will run the blocks: from now on wait() wakes it
    void start();

    // Waits until a DMA buffer is done in either direction. Returns how many speaker blocks can be written now
    uint32_t wait(uint32_t timeout_ms);
    esp_err_t write(const Block &block);
    // False if no microphone block is waiting
    bool read(Block &block);

    esp_err_t set_amplifier(bool on);

    // Times the microphone was not read soon enough
    uint32_t mic_overruns() const { return mic_overruns_.load(std::memory_order_relaxed); }
    // Blocks the speaker played without new data: heard as clicks or gaps
    uint32_t speaker_underruns() const { return speaker_underruns_.load(std::memory_order_relaxed); }
    // The start-up is not counted
    void clear_counters();

private:
    static constexpr size_t kSlots = 2;  // Stereo slots, so that 2 ms fill 64 bytes of DMA buffer
    using Frames = std::array<int16_t, kBlockSamples * kSlots>;

    static bool on_block_sent(i2s_chan_handle_t channel, i2s_event_data_t *event, void *codec);
    static bool on_block_received(i2s_chan_handle_t channel, i2s_event_data_t *event, void *codec);
    static bool on_speaker_underrun(i2s_chan_handle_t channel, i2s_event_data_t *event, void *codec);
    static bool on_mic_overrun(i2s_chan_handle_t channel, i2s_event_data_t *event, void *codec);
    bool wake_from_isr();

    esp_err_t open_i2s();
    esp_err_t open_codec(i2c_master_bus_handle_t i2c_bus, int mic_gain_db);
    esp_err_t check_buffer_size() const;

    i2s_chan_handle_t tx_ = nullptr;
    i2s_chan_handle_t rx_ = nullptr;
    const audio_codec_ctrl_if_t *ctrl_ = nullptr;
    const audio_codec_data_if_t *data_ = nullptr;
    const audio_codec_if_t *codec_ = nullptr;
    esp_codec_dev_handle_t device_ = nullptr;
    std::atomic<TaskHandle_t> waiter_{nullptr};
    std::atomic<uint32_t> free_blocks_{0};
    std::atomic<uint32_t> mic_overruns_{0};
    std::atomic<uint32_t> speaker_underruns_{0};
    Frames speaker_frames_{};
    Frames mic_frames_{};
};

}  // namespace board_audio

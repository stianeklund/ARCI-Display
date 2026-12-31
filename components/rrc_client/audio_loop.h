#pragma once

#include <array>
#include <atomic>

#include "board_audio.h"
#include "connection.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "keying_probe.h"
#include "level_meter.h"
#include "sidetone.h"
#include "sound_tap.h"
#include "usb_sound.h"

namespace rrc {

// The audio task: fills each block the speaker has room for, with the connection's sound and the sidetone, takes
// the microphone blocks and hands the radio's sound to the PC, and it or the sent microphone to the sound tap. The PC
// may get it through the listening filter, the tap never
class AudioLoop {
public:
    AudioLoop(board_audio::Codec &codec, Sidetone &sidetone, KeyingProbe &probe, UsbSound &usb, SoundTap &tap)
        : codec_(codec), sidetone_(sidetone), probe_(probe), usb_(usb), tap_(tap) {}
    AudioLoop(const AudioLoop &) = delete;
    AudioLoop &operator=(const AudioLoop &) = delete;

    // The codec must be open. The task then runs for good. With nullptr there is the sidetone alone
    void start(Connection *connection);

    TaskHandle_t task() const { return task_; }
    // Of what the codec delivers
    const LevelMeter &microphone_level() const { return level_; }
    // Failed writes, and waits in which the codec moved no data
    uint32_t errors() const { return errors_.load(std::memory_order_relaxed); }

private:
    static constexpr uint32_t kStackBytes = 4096;
    static constexpr size_t kMicrophoneBlocks = 4;  // Captured and not yet taken: evens out the two DMA queues

    static void task_entry(void *loop);
    void run();
    void fill_speaker(uint32_t blocks);
    void keep_microphone(const board_audio::Block &block);
    const board_audio::Block &next_microphone();

    board_audio::Codec &codec_;
    Sidetone &sidetone_;
    KeyingProbe &probe_;
    UsbSound &usb_;
    SoundTap &tap_;
    Connection *connection_ = nullptr;
    LevelMeter level_;
    std::array<board_audio::Block, kMicrophoneBlocks> microphone_{};
    size_t microphone_first_ = 0;
    size_t microphone_count_ = 0;
    TaskHandle_t task_ = nullptr;
    std::atomic<uint32_t> errors_{0};
    uint32_t written_ = 0;
    bool amplifier_on_ = false;
    StaticTask_t task_memory_{};
    StackType_t stack_[kStackBytes]{};
};

}  // namespace rrc

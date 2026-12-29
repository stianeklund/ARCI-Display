#pragma once

#include <atomic>
#include <cstdint>

#include "board_audio_format.h"
#include "esp_err.h"

// The board as a USB sound card: 48 kHz, 16 bit, mono in both directions. The codec's clock leads: the audio task
// moves one block each way for every block of the codec, and USB follows.
namespace usb_audio {

struct Stats {
    bool mounted;
    bool high_speed;
    bool out_open;  // PC to device
    bool in_open;   // Device to PC
    // Totals since the stream was last opened
    uint32_t out_under;  // Blocks of silence because the queue was empty
    uint32_t out_over;   // Packets that filled the queue up, so sound was lost
    uint32_t in_over;    // Samples the queue had no room for
    // Bytes in the queues, since the last call of stats()
    uint32_t out_fill_min;
    uint32_t out_fill_max;
    uint32_t in_fill_min;
    uint32_t in_fill_max;
    uint32_t feedback;     // 16.16, 0 if unknown
    uint32_t stack_free;   // Of the TinyUSB task, bytes
};

// Lowest and highest value since the last take(). One task adds, another takes; a value added at that moment may be
// counted in either period.
class Range {
public:
    void add(uint32_t value);
    void take(uint32_t &min, uint32_t &max);

private:
    std::atomic<uint32_t> min_{UINT32_MAX};
    std::atomic<uint32_t> max_{0};
};

// There is one USB peripheral, so one of these
class UsbAudio {
public:
    UsbAudio() = default;
    UsbAudio(const UsbAudio &) = delete;
    UsbAudio &operator=(const UsbAudio &) = delete;

    esp_err_t start();

    // Both from the audio task, once for every block of the codec. Neither waits.
    void to_pc(const board_audio::Block &block);
    // False: the block is silence
    bool from_pc(board_audio::Block &block);

    // Whether the PC plays to the device, and a number that changes each time it starts to
    bool out_open() const;
    uint32_t out_streams() const;

    Stats stats();

private:
    // Used by the audio task only
    uint32_t out_seen_ = 0;
    uint32_t in_seen_ = 0;

    std::atomic<uint32_t> out_under_{0};
    std::atomic<uint32_t> in_over_{0};
    Range out_fill_;
    Range in_fill_;
};

}  // namespace usb_audio

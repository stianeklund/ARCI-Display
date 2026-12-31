#pragma once

#include <cstdint>
#include <memory>

#include "board_audio_format.h"
#include "client_ports.h"

namespace rrc {

// OpenRRC's tone voices, shared by the engine task (start, release) and the audio task (render).
// The lock is a mutex, for its priority inheritance, and is held for one block at most.
class Sidetone : public ToneSource {
public:
    Sidetone();
    ~Sidetone();
    Sidetone(const Sidetone &) = delete;
    Sidetone &operator=(const Sidetone &) = delete;

    // False if there is no memory. Call before the other functions.
    bool init();

    // 0 (off) to 20, in steps of 2.5 dB
    void set_volume(uint8_t step);     // On the speaker
    void set_pc_volume(uint8_t step);  // In the PC's sound
    void start(uint16_t hz, uint8_t db, uint16_t duration_ms);
    void release(uint16_t release_ms);
    // Puts the tone in place of what the blocks hold
    void render(board_audio::Block &speaker, board_audio::Block &pc);
    bool render_tone(std::span<ToneSample> samples) override;

private:
    struct State;  // Holds OpenRRC's voices, whose C header stays in the .cpp file

    std::unique_ptr<State> state_;
};

}  // namespace rrc

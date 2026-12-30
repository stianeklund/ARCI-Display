// The sound of the client for whoever shows it. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <cstdint>

namespace rrc {

enum class SoundSource : uint8_t {
    kRadio,       // As received, before the speaker's volume and listening filter, the sidetone included
    kSent,        // The microphone as it goes to the radio unit, after the codec's gain. Silence while it does not
};

// Totals since start
struct AudioCounters {
    uint32_t speaker_underruns, mic_overruns;
    uint32_t frames, lost, late;  // Of the sound of the radio unit
    // Of its jitter buffer: see ReceiveStats
    uint32_t overflow, underrun, gap_filled, queue_min, queue_max;
};

}  // namespace rrc

// The sound of the client for whoever shows it. No ESP-IDF headers, so tests on the PC can use it.
#pragma once

#include <cstdint>

namespace rrc {

enum class SoundSource : uint8_t {
    kRadio,       // As the speaker plays it, before the volume, the sidetone included
    kMicrophone,  // As it is handed to the connection: after the codec's gain
};

// Totals since start
struct AudioCounters {
    uint32_t speaker_underruns, mic_overruns;
    uint32_t frames, lost, late;  // Of the sound of the radio unit
};

}  // namespace rrc

// What the sound scope costs, in the log every 10 s. Only with CONFIG_SOUND_SCOPE_LOG, else all of it is nothing
#pragma once

#include <cstdint>

#include "sdkconfig.h"

namespace sound_scope::log {

enum class Part : uint8_t {
    kSound,     // Reading the sound, the FFT and the new lines
    kDraw,      // The curve and the lines of the background
    kCopyCall,  // Starting the copies
    kCopyDone,  // From there to the end of the last one
    kCount,
};

#if CONFIG_SOUND_SCOPE_LOG
// Written with the client's own report, so that no tick waits for the console
void start();
// One writer for each part: a task or an interrupt
void took(Part part, int64_t us);
void skipped();  // A tick with a copy still under way
#else
inline void start() {}
inline void took(Part, int64_t) {}
inline void skipped() {}
#endif

}  // namespace sound_scope::log

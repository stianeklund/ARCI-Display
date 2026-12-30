// What the sound scope costs, in the log every 10 s. Only with CONFIG_SOUND_SCOPE_LOG, else all of it is nothing
#pragma once

#include <cstdint>

#include "sdkconfig.h"

namespace sound_scope::log {

enum class Part : uint8_t {
    kSound,          // Reading the sound, the FFT and the new lines
    kDraw,           // The rows of the waterfall, the curve and the lines of the background
    kCopyCall,       // Starting the copies of a tick
    kCurveDone,      // From the start of the curve's copies to the end of the last one
    kWaterfallDone,  // The same of the waterfall's
    kCount,
};

#if CONFIG_SOUND_SCOPE_LOG
// Written with the client's own report, so that no tick waits for the console
void start();
// One writer for each part: a task or an interrupt
void took(Part part, int64_t us);
void skipped();            // A tick with the curve's copy still under way
void waterfall_skipped();  // A tick with rows that had to wait for the waterfall's copy
#else
inline void start() {}
inline void took(Part, int64_t) {}
inline void skipped() {}
inline void waterfall_skipped() {}
#endif

}  // namespace sound_scope::log

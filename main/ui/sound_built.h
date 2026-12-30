// Whether the screens have sound to show. The client of a radio unit brings it, and so does a program that builds
// these screens on a PC with its own sound_scope (CONFIG_SOUND_SCOPE_HOST).
#pragma once

#include "remote_built.h"
#include "sdkconfig.h"

#if CONFIG_SOUND_SCOPE_HOST
constexpr bool kSoundOfHost = true;
#else
constexpr bool kSoundOfHost = false;
#endif
constexpr bool kSoundBuilt = kRemoteBuilt || kSoundOfHost;

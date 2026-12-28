// Whether this firmware has the client of a radio unit. The one place that asks the build option: everything that
// only a build with the client needs stands behind `if constexpr (kRemoteBuilt)` and is not linked into the others.
#pragma once

#include "sdkconfig.h"

#if CONFIG_RRC_CLIENT
constexpr bool kRemoteBuilt = true;
#else
constexpr bool kRemoteBuilt = false;
#endif

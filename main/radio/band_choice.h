// Changes of the frequency by touch: the bands and a typed frequency. Both move the VFO with the large frequency on the
// screen, so in split the receive one, and leave a memory channel for VFO A.
#pragma once

#include <cstdint>

#include "frequency_entry.h"
#include "pick.h"

namespace radio {

int band_in_use(const ChoiceState &state);  // The place in kBands as the radio counts it, -1 outside the bands

// One bit for each of kBands: too far away with the transverter offset
uint32_t bands_out_of_reach(const TransverterOffset &offset);

Pick pick_band(int option, const ChoiceState &state);

// SET: an empty entry only closes the keys, one that means no frequency of the radio leaves them open
Pick set_frequency(const FrequencyEntry &entry, const ChoiceState &state);

}  // namespace radio

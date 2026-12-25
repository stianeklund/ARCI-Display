#include <cstring>

#include "states.h"

namespace {

ui::StripData tuner(bool in) {
    return {.name = "TUNER",
            .options = {{{.label = "OUT", .chosen = !in},
                         {.label = "IN", .chosen = in},
                         {.label = "TUNE", .note = "transmits", .transmits = true}}}};
}

}  // namespace

ui::StripData strip_state(const char *state) {
    if (std::strncmp(state, "Choose_tuner", 12) == 0) return tuner(std::strcmp(state, "Choose_tuner_out") != 0);
    return {};
}

bool strip_open(const char *state) { return strip_state(state).name[0] != 0; }

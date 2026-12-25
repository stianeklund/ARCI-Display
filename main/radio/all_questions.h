// Everything the display shows, asked when the radio said that it is on (PS1). One question each time
#pragma once

#include <algorithm>
#include <iterator>
#include <string_view>

#include "section_questions.h"

namespace radio {

inline constexpr const char *kAllQuestions[] = {
    // First whether ARCI adds the transverter offset: it tells what the frequencies after it mean
    "UIXD;",
    // The state of the radio
    "AI;", "IF;", "TS;", "TP;", "PR;", "FR;", "FT;", "MD;", "ML;", "FA;", "FB;",
    "FL;", "GC;", "NT;", "XT;", "MC;", "RT;", "SH;", "SL;", "SP;", "SQ0;", "TO;", "PC;",
    "NR;", "NB;", "PA;", "RA;", "AC;", "VX;", "AG0;", "RG;", "LK;", "AN;", "FS;",
    // SSB and SSB-DATA: whether SH and SL are the two cuts, or width and shift
    "EX0280000;", "EX0290000;",
    // The other menus
    "EX0060000;", "EX0400000;", "EX0530000;",
    "EX0710000;", "EX0720000;", "EX0730000;", "EX0740000;",
    // Transverter offset and menu
    "XO;", "EX0560000;",
    // ARCI: whether the filter follows the VFO, and whether it tells what changes
    "UIFF;", "UIDE;",
};

// So a section of the settings does not have to ask again after these
constexpr bool all_questions_have(std::string_view section) {
    while (!section.empty()) {
        const std::string_view one = section.substr(0, section.find(';') + 1);
        if (std::ranges::find(kAllQuestions, one, [](const char *q) { return std::string_view(q); }) == std::end(kAllQuestions)) {
            return false;
        }
        section.remove_prefix(one.size());
    }
    return true;
}
static_assert(all_questions_have(kCwQuestions) && all_questions_have(kAudioQuestions) && all_questions_have(kCatQuestions) &&
              all_questions_have(kAntennaQuestions));

}  // namespace radio

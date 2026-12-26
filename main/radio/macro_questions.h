// Which macros ARCI must still tell us. It has no command for all, so they are asked by number.
#pragma once

#include <bitset>
#include <cstdint>

#include "macro_store.h"

namespace radio {

class MacroQuestions {
public:
    void ask_all();
    void answered(uint8_t id);

    // The next numbers to ask, a few in one message. Those without an answer come again after the last one,
    // but not without end. Empty when there is nothing more to ask
    MacroFrame next();

    // Every number has got its answer since ask_all()
    bool complete() const { return open_.none(); }

private:
    std::bitset<kMacroCount> open_;  // Number 1 comes first
    int next_id_ = 1;
    int rounds_left_ = 0;
};

}  // namespace radio

// Whether ARCI has told now what F1 to F6 run. Not every ARCI announces a macro that is changed at a PC, so what was
// known before can be wrong, and the new macro could transmit.
#pragma once

#include <array>
#include <bitset>
#include <cstdint>

#include "macro_store.h"

namespace radio {

class FKeyCheck {
public:
    enum class Answers : uint8_t {
        Waiting,
        All,
        Missing,  // Too long. They still count when they come
    };
    static constexpr uint32_t kAskAgainMs = 500;  // Long enough for the longest answers, also behind those to other questions
    static constexpr uint32_t kNoAnswerMs = 1000;

    void start(uint32_t now_ms);  // Answers of before do not count
    void stop();

    // What ARCI answered
    void places(const KeyPlaces &places, uint32_t now_ms);
    void macro(uint8_t id);

    // First for the places, then for the macros on them. Empty while there is nothing to ask
    MacroFrame next(uint32_t now_ms);
    Answers answers(uint32_t now_ms) const;

private:
    static constexpr int kKeys = 6;
    using Ids = std::bitset<kMacroCount>;  // Number 1 comes first

    Ids missing() const;
    bool complete() const { return places_told_ && missing().none(); }

    bool running_ = false;
    bool places_told_ = false;
    std::array<uint8_t, kKeys> on_keys_ = {};
    Ids told_;
    bool ask_now_ = false;
    uint32_t asked_at_ = 0;
    uint32_t waiting_since_ = 0;
};

}  // namespace radio

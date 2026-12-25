// What to ask the radio after a change of mode or DATA: each mode has its own filter, and CW has break-in instead of VOX.
#pragma once

#include <array>
#include <cstddef>

namespace radio {

class QueryList {
public:
    const char *const *begin() const { return commands_.data(); }
    const char *const *end() const { return commands_.data() + count_; }

private:
    friend class ModeQueries;
    void add(const char *command) { commands_[count_++] = command; }

    std::array<const char *, 4> commands_ = {};
    size_t count_ = 0;
};

class ModeQueries {
public:
    // cat_mode is P1 of MD. Empty when nothing changed, or when it is not a mode
    QueryList update(int cat_mode, bool data);

private:
    int mode_ = 0;  // 0: not known yet
    bool data_ = false;
};

}  // namespace radio

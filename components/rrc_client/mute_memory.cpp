#include "mute_memory.h"

#include <string_view>

namespace rrc {
namespace {

bool is_flag(char c) {
    return c == '0' || c == '1';
}

}  // namespace

bool MuteMemory::Message::take(uint8_t byte) {
    if (length < text.size()) {
        text[length++] = static_cast<char>(byte);
    }
    return byte == ';';
}

void MuteMemory::from_display(std::span<const uint8_t> cat) {
    for (const uint8_t byte : cat) {
        if (display_.take(byte)) {
            if (std::string_view{display_.text.data(), display_.length} == "RRM0;") {
                forget();
            }
            display_.length = 0;
        }
    }
}

void MuteMemory::from_unit(std::span<const uint8_t> cat) {
    for (const uint8_t byte : cat) {
        if (!unit_.take(byte)) {
            continue;
        }
        const std::string_view message{unit_.text.data(), unit_.length};
        unit_.length = 0;
        if (message.size() != 6 || !message.starts_with("RRM") || !is_flag(message[3]) || !is_flag(message[4]) ||
            message[5] != ';') {
            continue;
        }
        if (message[3] == '1') {
            muted_ = true;
            attempts_left_ = 0;
        } else if (attempts_left_ == 0) {  // While restoring, this is the new call from before the request
            muted_ = false;
        }
    }
}

void MuteMemory::restore() {
    attempts_left_ = muted_ ? kAttempts : 0;
}

bool MuteMemory::ask_again() {
    if (attempts_left_ == 0) {
        return false;
    }
    --attempts_left_;
    return true;
}

void MuteMemory::forget() {
    muted_ = false;
    attempts_left_ = 0;
}

}  // namespace rrc

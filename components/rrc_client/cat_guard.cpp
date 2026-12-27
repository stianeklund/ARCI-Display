#include "cat_guard.h"

#include <algorithm>
#include <string_view>

namespace rrc {
namespace {

constexpr uint8_t kFirstPrintable = 0x20;
constexpr uint8_t kLastPrintable = 0x7e;

bool is_letter(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

char upper(char c) {
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

// `name` in capitals, `parameters` without the ';'
bool may_pass(std::string_view name, std::string_view parameters) {
    const bool reads = parameters.empty();
    const bool stops = parameters == "0";
    if (name == "TX") {
        return false;
    }
    if (name == "KY" || name == "PB" || name == "CA" || name == "VX") {
        return reads || stops;
    }
    if (name == "AC") {
        return reads || (parameters.size() == 3 && parameters.back() == '0');
    }
    if (name == "EX" && parameters.starts_with("076")) {
        return std::ranges::all_of(parameters.substr(3), [](char c) { return c == '0'; });
    }
    return true;
}

}  // namespace

std::span<const uint8_t> CatGuard::take(uint8_t byte) {
    // The radio might skip over other bytes, so they never reach it
    if (byte < kFirstPrintable || byte > kLastPrintable || (length_ == 0 && byte == ' ')) {
        return {};
    }
    if (byte != ';') {
        if (length_ < command_.size() - 1) {
            command_[length_++] = byte;
        } else {
            too_long_ = true;
        }
        return {};
    }
    const std::string_view text{reinterpret_cast<const char *>(command_.data()), length_};
    const bool named = text.size() >= 2 && is_letter(text[0]) && is_letter(text[1]);
    const std::array<char, 3> name = named ? std::array<char, 3>{upper(text[0]), upper(text[1])}
                                           : std::array<char, 3>{'?', '?'};
    // A lone ';' only ends what the radio may still hold
    const bool allowed = !too_long_ && (text.empty() || (named && may_pass(name.data(), text.substr(2))));

    command_[length_] = ';';
    const size_t length = length_ + 1;
    length_ = 0;
    too_long_ = false;
    if (!allowed) {
        ++dropped_;
        last_dropped_ = name;
        return {};
    }
    return {command_.data(), length};
}

}  // namespace rrc

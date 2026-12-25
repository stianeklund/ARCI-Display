#include "radio_text.h"

namespace radio {
namespace {

constexpr int64_t kStartOf2001 = 978'307'200;

char *put_number(char *out, uint32_t value, int min_digits) {
    std::array<char, 10> digits;
    int count = 0;
    do {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    } while (value != 0 || count < min_digits);
    while (count > 0) *out++ = digits[--count];
    return out;
}

}  // namespace

std::array<char, 13> frequency_text(uint32_t hz) {
    std::array<char, 13> text = {};
    char *out = put_number(text.data(), hz / 1'000'000, 1);
    *out++ = '.';
    out = put_number(out, hz / 1000 % 1000, 3);
    *out++ = '.';
    put_number(out, hz % 1000, 3);
    return text;
}

std::array<char, 16> offset_text(int hz) {
    std::array<char, 16> text = {};
    const uint32_t tens = (hz < 0 ? 0u - static_cast<uint32_t>(hz) : static_cast<uint32_t>(hz)) / 10;
    char *out = text.data();
    if (tens == 0) {
        *out = '0';
        return text;
    }
    if (hz > 0) {
        *out++ = '+';
    } else {
        for (const char c : {'\xE2', '\x88', '\x92'}) *out++ = c;  // U+2212, as wide as the plus
    }
    out = put_number(out, tens / 100, 1);
    *out++ = '.';
    put_number(out, tens % 100, 2);
    return text;
}

std::array<char, 4> memory_channel_text(int channel) {
    std::array<char, 4> text = {};
    if (channel < 0 || channel > 999) return text;
    char *out = text.data();
    if (channel >= 100 && channel < 120) {
        *out++ = channel < 110 ? 'P' : 'E';
        put_number(out, static_cast<uint32_t>(channel % 10), 2);
    } else {
        put_number(out, static_cast<uint32_t>(channel), 2);
    }
    return text;
}

bool clock_is_set(int64_t utc_seconds) { return utc_seconds >= kStartOf2001; }

std::array<char, 9> clock_text(int64_t utc_seconds) {
    if (!clock_is_set(utc_seconds)) return {"--:--:--"};
    const uint32_t second = static_cast<uint32_t>(utc_seconds % 86400);
    std::array<char, 9> text = {};
    char *out = put_number(text.data(), second / 3600, 2);
    *out++ = ':';
    out = put_number(out, second / 60 % 60, 2);
    *out++ = ':';
    put_number(out, second % 60, 2);
    return text;
}

const char *mode_name(int cat_mode) {
    switch (cat_mode) {
        case 1: return "LSB";
        case 2: return "USB";
        case 3: return "CW";
        case 4: return "FM";
        case 5: return "AM";
        case 6: return "FSK";
        case 7: return "CW-R";
        case 9: return "FSK-R";
        default: return "---";
    }
}

const char *agc_name(int cat_agc) {
    switch (cat_agc) {
        case 0: return "OFF";
        case 1: return "SLOW";
        case 2: return "FAST";
        default: return "?";
    }
}

}  // namespace radio

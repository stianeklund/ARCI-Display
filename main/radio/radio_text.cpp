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

char *put_minus(char *out) {
    for (const char c : {'\xE2', '\x88', '\x92'}) *out++ = c;  // U+2212, as wide as the plus
    return out;
}

char *put_tenths(char *out, uint32_t tenths) {
    out = put_number(out, tenths / 10, 1);
    *out++ = '.';
    return put_number(out, tenths % 10, 1);
}

struct Band {
    const char *name;
    uint32_t low_hz, high_hz;
};

constexpr Band kBands[] = {
    {"160 m", 1'800'000, 2'000'000},  {"80 m", 3'500'000, 3'800'000},   {"60 m", 5'250'000, 5'450'000},
    {"40 m", 7'000'000, 7'200'000},   {"30 m", 10'100'000, 10'150'000}, {"20 m", 14'000'000, 14'350'000},
    {"17 m", 18'068'000, 18'168'000}, {"15 m", 21'000'000, 21'450'000}, {"12 m", 24'890'000, 24'990'000},
    {"10 m", 28'000'000, 29'700'000}, {"6 m", 50'000'000, 54'000'000},
};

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
        out = put_minus(out);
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

const char *band_name(uint32_t hz) {
    for (const Band &band : kBands) {
        if (hz >= band.low_hz && hz <= band.high_hz) return band.name;
    }
    return "\xE2\x80\x93";  // U+2013
}

std::array<char, 12> split_offset_text(uint32_t receive_hz, uint32_t transmit_hz) {
    std::array<char, 12> text = {};
    char *out = text.data();
    const bool below = transmit_hz < receive_hz;
    const uint32_t offset = below ? receive_hz - transmit_hz : transmit_hz - receive_hz;
    const uint32_t tenths = offset / 100 + (offset % 100 >= 50);
    if (below && tenths != 0) {
        out = put_minus(out);
    } else {
        *out++ = '+';
    }
    const uint32_t khz = offset / 1000 + (offset % 1000 >= 500);
    if (tenths < 1000) {
        put_tenths(out, tenths);
    } else if (khz < 1000) {
        put_number(out, khz, 1);
    } else {
        out = put_tenths(out, offset / 100'000 + (offset % 100'000 >= 50'000));
        *out = 'M';
    }
    return text;
}

std::array<char, 8> filter_width_text(int hz) {
    std::array<char, 8> text = {};
    if (hz <= 0 || hz > 99'000) return text;
    if (hz < 1000) {
        put_number(text.data(), static_cast<uint32_t>(hz), 1);
    } else {
        *put_tenths(text.data(), static_cast<uint32_t>(hz + 50) / 100) = 'k';
    }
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

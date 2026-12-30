#include "main_screen/large_filter_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace ui {
namespace {

using namespace main_layout;
using Data = LargeFilterData;
using Form = Data::Form;
using Layout = LargeFilterLayout;
using Label = Layout::Label;
using Ink = Layout::Ink;
using Zone = Layout::Zone;

constexpr float kCloseX = kWidth - 112;       // CLOSE of the strip
constexpr float kFrameEnd = kCloseX - 20;     // What the strip leaves for the filter and its keys
constexpr float kFilterX = kMargin + 142;     // The keys A and B, or the value, come before it
constexpr float kListeningX = Layout::kListenX + Layout::kListenWidth + 16;  // With the key LISTEN too
constexpr float kNotchX = kMargin + Layout::kKeysWidth + 86;
constexpr float kFigureGap = 9, kSmallFigureGap = 8, kWordGap = 7;
constexpr float kRoomInside = 130;            // Of a filter with both figures in it
constexpr float kRoomBeforeRuler = 12;        // A figure may reach there
constexpr float kNotchHalf = 6, kWideNotchHalf = 12;
constexpr TextSize kFigure = TextSize::k28, kSmallFigure = TextSize::k20, kWord = TextSize::k16, kNotchWord = TextSize::k18;
constexpr char kLowCut[] = "LOW CUT", kHighCut[] = "HIGH CUT";

struct Number {
    std::array<char, 16> text = {};
    explicit Number(int value, const char *unit = "") { std::snprintf(text.data(), text.size(), "%d%s", value, unit); }
    float width(TextSize size) const { return text_width(text.data(), size); }
};

Label label(const char *text, float x, float y, TextSize size, Ink ink, Align align) {
    Label label = {.x = x, .y = y, .size = size, .ink = ink, .align = align};
    std::snprintf(label.text.data(), label.text.size(), "%s", text);
    return label;
}

Number bandwidth(const Data &data) {
    if (data.width_hz < 1000) return Number(data.width_hz, " Hz");
    Number text(0);
    const int tenths = (data.width_hz + 50) / 100;
    std::snprintf(text.text.data(), text.text.size(), "%d.%d kHz", tenths / 10, tenths % 10);
    return text;
}

bool moves_low(FilterHandle handle) {
    return handle == FilterHandle::LowCut || handle == FilterHandle::Width || handle == FilterHandle::Shift;
}
bool moves_high(FilterHandle handle) {
    return handle == FilterHandle::HighCut || handle == FilterHandle::Width || handle == FilterHandle::Shift;
}

// Handles that come close share the room between them. The border between two always lies between their lines, so that a
// finger on a line takes what it sees. Only lines closer than a finger can aim leave it some play, to keep all of them wide enough
void separate(std::span<Zone> zones, float from, float to) {
    constexpr float kApart = 20, kBesideLine = 5, kPlay = 28;
    if (zones.empty()) return;
    for (size_t i = 1; i < zones.size(); i++) {  // The order of equal ones stays
        for (size_t j = i; j > 0 && zones[j].anchor < zones[j - 1].anchor; j--) std::swap(zones[j], zones[j - 1]);
    }

    // Border i is at the left of zone i. The first and the last one stand still
    std::array<float, Layout::kMaxZones + 1> least, most, border;
    const size_t last = zones.size();
    least[0] = most[0] = from;
    least[last] = most[last] = to;
    for (size_t i = 1; i < last; i++) {
        const float a = zones[i - 1].anchor, b = zones[i].anchor, beside = b - a < kApart ? -kPlay : kBesideLine;
        least[i] = a + beside;
        most[i] = b - beside;
    }
    // As wide as all of them can be, up to the width of a finger
    const auto fits = [&](float width) {
        float at = from;
        for (size_t i = 1; i <= last; i++) {
            at = std::max(least[i], at + width);
            if (at > most[i]) return false;
        }
        return true;
    };
    float width = Layout::kLeastZone;
    while (width > 0 && !fits(width)) width--;
    for (size_t i = last; i-- > 1;) most[i] = std::min(most[i], most[i + 1] - width);

    border[0] = from;
    border[last] = to;
    for (size_t i = 1; i < last; i++) {
        const Zone &a = zones[i - 1], &b = zones[i];
        const float wanted = a.right <= b.left ? (a.right + b.left) / 2 : (a.anchor + b.anchor) / 2;
        const float nearest = std::max(least[i], border[i - 1] + width);
        border[i] = std::clamp(wanted, nearest, std::max(nearest, most[i]));
    }
    for (size_t i = 0; i < last; i++) {
        Zone &zone = zones[i];
        const float before = border[i], after = border[i + 1];
        zone.left = std::clamp(zone.left, before, after);
        zone.right = std::clamp(zone.right, before, after);
        const auto missing = [&zone] { return std::max(0.0f, Layout::kLeastZone - (zone.right - zone.left)); };
        zone.left = std::max(before, zone.left - missing());
        zone.right = std::min(after, zone.right + missing());
    }
}

}  // namespace

Rect LargeFilterLayout::Label::area() const {
    if (text[0] == 0) return {};
    constexpr float kMore = 2, kLineHeight = 1.2f;  // Letters may reach a little outside their width
    const float width = text_width(text.data(), size, weight), height = static_cast<float>(size) * kLineHeight;
    const float from = align == Align::Left ? x : align == Align::Right ? x - width : x - width / 2;
    return {from - kMore, y - height / 2, width + 2 * kMore, height};
}

float LargeFilterLayout::place(float hz) const {
    const float share = (hz - ruler.from_hz) / static_cast<float>(ruler.to_hz - ruler.from_hz);
    const float x = left + std::clamp(share, 0.0f, 1.0f) * (right - left);
    return mirrored ? flipped(x) : x;
}

LargeFilterLayout LargeFilterLayout::of(const LargeFilterData &data) {
    LargeFilterLayout at;
    if (data.form == Form::Closed) return at;
    at.ruler = data.ruler;
    at.left = data.form == Form::Notch ? kNotchX : data.form == Form::Filter && data.listen ? kListeningX : kFilterX;
    at.right = data.form == Form::Notch ? kFrameEnd - kSignWidth - 10 : data.form == Form::Filter ? kFrameEnd : kWidth - kMargin;

    const float high_line = kFigureY - 13;
    if (data.known()) {
        at.low = at.place(static_cast<float>(data.low_hz));
        at.high = at.place(static_cast<float>(data.high_hz));
        at.slope = std::min(6.0f, (at.high - at.low) * 0.2f);
        at.lines[kLow] = {at.low, high_line, true, moves_low(data.active)};
        at.lines[kHigh] = {at.high, high_line, true, moves_high(data.active)};
        if (data.pitch_hz > 0 && data.form != Form::Notch) at.mark = at.place(static_cast<float>(data.pitch_hz));
    }
    if (data.listening && data.radio_high_hz >= data.radio_low_hz) {
        at.radio_from = at.place(static_cast<float>(data.radio_low_hz));
        at.radio_to = at.place(static_cast<float>(data.radio_high_hz));
    }
    if (data.notch_hz > 0) {
        const float notch = at.place(static_cast<float>(data.notch_hz)), half = data.notch_wide ? kWideNotchHalf : kNotchHalf;
        const bool active = data.active == FilterHandle::Notch;
        at.lines[kNotch] = {notch, active ? high_line : kTop - 7, true, active};
        at.gap_from = std::max(at.low, notch - half);
        at.gap_to = std::max(at.gap_from, std::min(at.high, notch + half));
    }
    data.form == Form::Notch ? at.place_notch_figures(data) : at.place_figures(data);
    at.place_name(data);
    at.place_zones(data);
    if (data.mirrored) at.mirror(data);
    return at;
}

// All that stands on the ruler, placed as usual, goes to the other side of it. The name, the value and the keys stay, and
// the zones were turned by place_zones()
void LargeFilterLayout::mirror(const LargeFilterData &data) {
    mirrored = true;
    const auto flip_pair = [this](float &from, float &to) {
        const float old = from;
        from = flipped(to);
        to = flipped(old);
    };
    if (data.known()) flip_pair(low, high);
    if (radio_to > radio_from) flip_pair(radio_from, radio_to);
    if (gap_to > gap_from) flip_pair(gap_from, gap_to);
    if (mark > 0) mark = flipped(mark);
    for (Line &line : lines) {
        if (line.shown) line.x = flipped(line.x);
    }
    for (const size_t i : {kLowFigure, kLowWord, kHighFigure, kHighWord, kNotchWord}) {
        Label &label = labels[i];
        if (label.text[0] == 0) continue;
        label.x = flipped(label.x);
        if (label.align != Align::Center) label.align = label.align == Align::Left ? Align::Right : Align::Left;
    }
}

// The figures of both edges beside them, inside the filter when there is room, and the word at the notch
void LargeFilterLayout::place_figures(const LargeFilterData &data) {
    float inner_left = low, inner_right = high;  // Between the figures
    if (data.known()) {
        const Number l(std::max(0, data.low_hz)), h(data.high_hz);
        const float l_width = l.width(kFigure), h_width = h.width(kFigure), room = high - low;
        const bool cuts = data.handles == Data::Handles::Cuts, inside = cuts && room > kRoomInside;
        const bool words = inside && data.notch_hz == 0 &&
                           room > l_width + h_width + text_width(kLowCut, kWord) + text_width(kHighCut, kWord) + 56;
        const Ink l_ink = lines[kLow].active ? Ink::On : Ink::Value, h_ink = lines[kHigh].active ? Ink::On : Ink::Value;

        if (!inside && low - l_width - 12 > left - kRoomBeforeRuler) {
            labels[kLowFigure] = label(l.text.data(), low - kFigureGap, kFigureY, kFigure, l_ink, Align::Right);
        } else {
            labels[kLowFigure] = label(l.text.data(), low + kFigureGap, kFigureY, kFigure, l_ink, Align::Left);
            inner_left += kFigureGap + l_width;
        }
        if (!inside && high + h_width + 12 < right) {
            labels[kHighFigure] = label(h.text.data(), high + kFigureGap, kFigureY, kFigure, h_ink, Align::Left);
        } else {
            labels[kHighFigure] = label(h.text.data(), high - kFigureGap, kFigureY, kFigure, h_ink, Align::Right);
            inner_right -= kFigureGap + h_width;
        }
        if (words) {
            const auto ink = [](const Line &line) { return line.active ? Ink::On : Ink::Idle; };
            labels[kLowWord] = label(kLowCut, inner_left + kWordGap, kFigureY, kWord, ink(lines[kLow]), Align::Left);
            labels[kHighWord] = label(kHighCut, inner_right - kWordGap, kFigureY, kWord, ink(lines[kHigh]), Align::Right);
        }
    }

    Line &notch = lines[kNotch];
    if (!notch.shown) return;
    if (notch.active) {
        for (const size_t figure : {kLowFigure, kHighFigure}) {
            const Rect area = labels[figure].area();
            if (notch.x > area.x - 2 && notch.x < area.x + area.w + 2) notch.top = kTop - 4;  // Not through the figure
        }
        return;
    }
    const float half = text_width("NOTCH", ui::kNotchWord) / 2;
    if (notch.x > low && notch.x < high && inner_right - inner_left > 2 * half + 20) {
        const float x = std::clamp(notch.x, inner_left + half + 10, inner_right - half - 10);
        labels[kNotchWord] = label("NOTCH", x, kFigureY, ui::kNotchWord, Ink::On, Align::Center);
    }
}

// The notch has the large figure here. Those of the edges give way to it
void LargeFilterLayout::place_notch_figures(const LargeFilterData &data) {
    const Number l(std::max(0, data.low_hz)), h(data.high_hz), n(data.notch_hz, " Hz");
    const float l_width = l.width(kSmallFigure) + 20, h_width = h.width(kSmallFigure) + 20, n_width = n.width(kFigure);
    const Line &notch = lines[kNotch];
    bool low_inside = high - low > l_width + h_width, high_inside = low_inside;
    bool low_outside = low - l_width > left, high_outside = high + h_width < right;
    if (notch.shown) {
        const float x = notch.x;
        const bool at_right = right - x > n_width + h_width * 0.6f || x - left < n_width + 14;
        labels[kNotchWord] = label(n.text.data(), at_right ? x + kFigureGap : x - kFigureGap, kFigureY, kFigure, Ink::On,
                                   at_right ? Align::Left : Align::Right);
        const float from = at_right ? x - 4 : x - 10 - n_width, to = at_right ? x + 10 + n_width : x + 4;
        const bool beside_low = low + l_width < from || low > to, beside_high = high - h_width > to || high < from;
        low_inside = low + l_width < high && beside_low;
        high_inside = high - h_width > low && beside_high && (!low_inside || high - low > l_width + h_width);
        low_outside = low_outside && (low < from || low - l_width > to);
        high_outside = high_outside && (high > to || high + h_width < from);
        const float cover_from = at_right ? x + 3 : x - 14 - n_width, cover_to = at_right ? x + 14 + n_width : x - 3;
        for (Line *line : {&lines[kLow], &lines[kHigh]}) {
            if (line->x > cover_from && line->x < cover_to) line->top = kTop - 4;
        }
    }
    if (!data.known()) return;
    const float y = kFigureY + 2;
    if (low_inside) {
        labels[kLowFigure] = label(l.text.data(), low + kSmallFigureGap, y, kSmallFigure, Ink::Value, Align::Left);
    } else if (low_outside) {
        labels[kLowFigure] = label(l.text.data(), low - kSmallFigureGap, y, kSmallFigure, Ink::Value, Align::Right);
    }
    if (high_inside) {
        labels[kHighFigure] = label(h.text.data(), high - kSmallFigureGap, y, kSmallFigure, Ink::Value, Align::Right);
    } else if (high_outside) {
        labels[kHighFigure] = label(h.text.data(), high + kSmallFigureGap, y, kSmallFigure, Ink::Value, Align::Left);
    }
}

// What is being turned and its value at the left, or how wide the filter is
void LargeFilterLayout::place_name(const LargeFilterData &data) {
    if (data.form == Form::Notch) return;
    const bool cuts = data.handles == Data::Handles::Cuts, knob = data.form == Form::Knob;
    const char *name = nullptr;
    int value = 0;
    if (data.active == FilterHandle::Notch && data.notch_hz > 0) {
        name = "NOTCH";
        value = data.notch_hz;
    } else if (data.active == FilterHandle::Shift && !cuts) {
        name = "SHIFT";
        value = data.center_hz;
    }
    const std::array<char, 16> width = data.known() ? bandwidth(data).text : std::array<char, 16>{"---"};
    if (!knob) {
        std::array<char, 16> own = width;
        if (name != nullptr) std::snprintf(own.data(), own.size(), "%s %d", name, value);
        labels[kName] = label(own.data(), kMargin, kFigureY, TextSize::k20, name != nullptr ? Ink::On : Ink::Value, Align::Left);
        return;
    }
    const std::array<char, 16> own = name != nullptr ? Number(value, " Hz").text : width;
    const char letter = data.filter == 0 ? 'A' : data.filter == 1 ? 'B' : '\0';
    std::array<char, 16> title;
    std::snprintf(title.data(), title.size(), "%s %c", data.listening ? "LISTEN" : "FILTER", letter);
    if (name == nullptr && data.active == FilterHandle::Width) name = "WIDTH";
    // Where the name is that of the control, a line below says whose it is
    if (name != nullptr && data.listening) labels[kListen] = label(title.data(), kMargin, kFigureY + 66, TextSize::k16, Ink::On, Align::Left);
    if (name == nullptr) name = title.data();
    labels[kName] = label(name, kMargin, kFigureY, TextSize::k20, Ink::On, Align::Left);
    labels[kName].weight = Weight::Wide;  // As in the small filter
    labels[kValue] = label(own.data(), kMargin, kFigureY + 36, TextSize::k28, Ink::Value, Align::Left);
}

void LargeFilterLayout::place_zones(const LargeFilterData &data) {
    const auto add = [this, &data](FilterHandle handle, float x, float width, float anchor, float factor = 1) {
        if (data.mirrored) {
            x = flipped(x + width);
            anchor = flipped(anchor);
        }
        zones[zone_count++] = {handle, x, x + width, factor, anchor};
    };
    if (data.form == Form::Notch) {
        if (lines[kNotch].shown) add(FilterHandle::Notch, left, right - left, lines[kNotch].x);
        return;
    }
    const float middle = (low + high) / 2, width = high - low;
    if (data.known() && data.handles == Data::Handles::Cuts) {
        const float wide = std::clamp(width / 2 + 36, kLeastZone, 90.0f);
        add(FilterHandle::LowCut, std::min(low - 36, middle - wide), wide, low);
        add(FilterHandle::HighCut, std::max(high + 36 - wide, middle), wide, high);
    } else if (data.known()) {
        // A narrow filter has the shift on its left half and the width on its right half
        const bool shift = data.handles == Data::Handles::WidthAndShift, wide = width >= 120;
        if (wide || !shift) add(FilterHandle::Width, std::min(low - 26, middle - (wide ? 90 : 56)), 56, low, -2);
        if (shift && wide) {
            // In the middle, without a line of its own there. It gives way to the notch, into the larger half
            const float notch = lines[kNotch].shown ? lines[kNotch].x : low;
            const float x = std::abs(notch - middle) > 30 ? middle : notch > middle ? (low + notch) / 2 : (notch + high) / 2;
            add(FilterHandle::Shift, x - 30, 60, x);
        } else if (shift) {
            add(FilterHandle::Shift, middle - 60, 60, low);
        }
        add(FilterHandle::Width, std::max(high - 30, middle + (wide ? 30 : 0)), 60, high, 2);
    }
    if (lines[kNotch].shown) add(FilterHandle::Notch, lines[kNotch].x - 28, 56, lines[kNotch].x);
    const bool knob = data.form == Form::Knob;
    separate({zones.data(), static_cast<size_t>(zone_count)}, knob ? 0 : left - 8, knob ? kWidth : right + 16);
}

}  // namespace ui

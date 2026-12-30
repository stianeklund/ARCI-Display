// Where the ink of the function words and of the bottom row lies: a word with its triangle stays with its own bar, and
// also the widest values of the bottom row keep clear of each other and of the margin.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "main_screen/bottom_row.h"
#include "main_screen/function_row.h"
#include "main_screen/layout.h"
#include "screen.h"

namespace {

using ui::FunctionKey;
using ui::LampState;
using namespace ui::main_layout;

constexpr float kBesideBar = 1;           // A.NOTCH may be this much longer than its bar, at each end
constexpr float kPixel = 1 / ui::kScale;  // The smooth edge of a letter and the edge of the bar are rounded

int failures = 0;

void check(bool good, const std::string &where, const char *what) {
    if (good) return;
    failures++;
    std::printf("FAILED  %s: %s\n", where.c_str(), what);
}

struct Span {
    float from, to;  // In logical units
};

// Every piece of ink between two heights: mostly one for each letter
std::vector<Span> ink(float top, float bottom) {
    const auto pixels = picture();
    const int first = static_cast<int>(top * ui::kScale), last = static_cast<int>(bottom * ui::kScale);
    const uint16_t paper = pixels[static_cast<size_t>(first) * ui::kScreenWidthPx];
    std::vector<Span> found;
    for (int x = 0; x < ui::kScreenWidthPx; x++) {
        bool any = false;
        for (int y = first; y < last; y++) any |= pixels[static_cast<size_t>(y) * ui::kScreenWidthPx + x] != paper;
        if (!any) continue;
        const float at = x / ui::kScale, end = (x + 1) / ui::kScale;
        if (found.empty() || at - found.back().to >= 0.5f) found.push_back({at, end});
        found.back().to = end;
    }
    return found;
}

// The pieces with their middle in some columns
std::vector<Span> pieces_in(const std::vector<Span> &all, int column, int columns) {
    std::vector<Span> found;
    for (const Span &piece : all) {
        const float middle = (piece.from + piece.to) / 2 - column_x(column);
        if (middle > 0 && middle < columns * kColumnPitch) found.push_back(piece);
    }
    return found;
}

// The ink of the letters in the column of one function word. The triangle is the last piece, if there is one
struct WordInk {
    float letters = 0;  // Their width
    Span all = {};
};

WordInk word_ink(int column, bool triangle) {
    const std::vector<Span> pieces = pieces_in(ink(kTopPanelHeight - 30, kTopPanelHeight - 8), column, 1);
    if (pieces.size() < (triangle ? 2u : 1u)) return {};
    const Span &last_letter = pieces[pieces.size() - (triangle ? 2 : 1)];
    return {last_letter.to - pieces.front().from, {pieces.front().from, pieces.back().to}};
}

struct Word {
    FunctionKey key;
    const char *text;
    bool opens_strip;
};
constexpr Word kWords[] = {{FunctionKey::Vox, "VOX", false},           {FunctionKey::Xvtr, "XVTR", false},
                           {FunctionKey::Tuner, "AT", true},           {FunctionKey::Proc, "PROC", false},
                           {FunctionKey::Preamp, "PRE", false},        {FunctionKey::Attenuator, "ATT", false},
                           {FunctionKey::Notch, "NOTCH", true},        {FunctionKey::Notch, "A.NOTCH", true},
                           {FunctionKey::NoiseReduction, "NR2", true}, {FunctionKey::NoiseBlanker, "NB3", true}};

void check_function_words() {
    lv_obj_t *screen = ui::create_screen();
    ui::create_panel(screen, {0, 0, ui::kWidth, kTopPanelHeight}, ui::color::kPanel);
    lv_screen_load(screen);
    for (const Word &word : kWords) {
        const int column = static_cast<int>(word.key);
        const float bar = column_x(column) + kBarGap / 2;
        ui::FunctionWord shown;
        shown.create(screen, word.key, {});
        shown.show(word.text, LampState::On, true);
        sim_refresh_us();
        const WordInk with = word_ink(column, word.opens_strip);
        shown.show(word.text, LampState::On, false);
        sim_refresh_us();
        const WordInk without = word_ink(column, false);
        std::printf("%-8s letters %5.1f, from %5.1f to %5.1f of a bar of %.1f\n", word.text, with.letters, with.all.from - bar,
                    with.all.to - bar, kBarWidth);
        check(with.letters > 0 && without.letters > 0, word.text, "is not there");
        check(with.all.from >= bar - kBesideBar - kPixel && with.all.to <= bar + kBarWidth + kBesideBar + kPixel, word.text, "is wider than its bar");
        check(std::abs(with.letters - without.letters) <= 1.01f, word.text, "changes its letters when the triangle goes");
    }
    lv_screen_load(ui::create_screen());
    lv_obj_delete(screen);
}

void check_bottom_values() {
    constexpr float kApart = 8;
    constexpr struct {
        int column, columns;
    } kFields[] = {{0, 2}, {2, 1}, {3, 1}, {4, 2}, {6, 1}, {7, 1}, {8, 1}};
    constexpr float kValueY = kBottomRowY + 52;
    lv_obj_t *screen = ui::create_screen();
    lv_screen_load(screen);
    ui::BottomRow row;
    row.create(screen, true, {});
    for (const char *mode : {"FSK-R", "CW-R", "USB"}) {
        const bool data_on = std::string_view(mode) == "USB";  // "USB-D" is the widest
        for (const char *antenna : {"Long wire to the north", "Fan Dipole", "Kortbølge Østfold"}) {
            row.show({.radio = ui::RadioState::Receive, .mode = mode, .band = "160 m", .agc = "SLOW", .antenna = antenna,
                      .data_on = data_on, .shifts = {.split = true, .rit = true, .xit = true, .split_offset = "+36.1M",
                                                .offset = "\u22129.99"}});
            sim_refresh_us();
            const std::string where = std::string(mode) + ", " + antenna;
            const std::vector<Span> all = ink(kValueY - 9, kValueY + 9);
            check(!all.empty() && all.front().from >= kMargin - 1, where, "starts before the margin");
            check(!all.empty() && all.back().to <= ui::kWidth - kMargin + 1, where, "ends after the margin");
            float end = -kApart;  // Of the value before
            for (const auto &field : kFields) {
                const std::vector<Span> value = pieces_in(all, field.column, field.columns);
                check(!value.empty() && value.front().from >= end + kApart, where, "two values nearly touch");
                if (!value.empty()) end = value.back().to;
            }
        }
    }
    lv_screen_load(ui::create_screen());
    lv_obj_delete(screen);
}

}  // namespace

int main() {
    start_display();
    check_function_words();
    check_bottom_values();
    std::printf(failures == 0 ? "all good\n" : "%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}

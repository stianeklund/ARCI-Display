// What the user chose for the main screen, changed while it works
#include "model/growth.h"
#include "model/main_view_filter_bench.h"

namespace {

using ui::FunctionTouch;
using ui::KeyNamesShown;
using ui::MetersAtTop;

template <typename Key>
void check_sends(Key key, const std::string &wanted, const std::string &what) {
    take_sent();
    tap(key);
    const std::string sent = take_sent();
    check(sent == wanted, what + " sends " + sent + ", not " + wanted);
}

// ---- F-key names

void test_key_names(KeyNamesShown names, const std::string &what) {
    choose(radio_key_names_shown_subject, names);
    check_picture("SSB_receive", what + ": chosen on receive");

    check_sends(BottomKey::Split, "FR0;FT1;FR;FT;", what + ": SPLIT");
    run_with_messages(1500);  // The radio does not answer
    check_sends(BottomKey::Rit, "RT1;RT;", what + ": RIT");
    check_sends(BottomKey::Rit, "RT0;RT;", what + ": RIT again");
    check_sends(BottomKey::Xit, "XT1;XT;", what + ": XIT");
    check_sends(BottomKey::Xit, "XT0;XT;", what + ": XIT again");
    check_sends(BottomKey::Data, "DA1;DA;PR;SH;SL;", what + ": DATA");
    ssb_again();
    check_sends(BottomKey::Antenna, "", what + ": an antenna that is only shown");
    check_picture("SSB_receive", what + ": after the touches");

    tap(BottomKey::Mode);
    check_picture("Choose_mode", what + ": the strip of the mode");
    run_with_messages(500);
    tap(kClose.x, kClose.y);
    check_picture("SSB_receive", what + ": the strip closed");

    event(Kind::Tx);
    event(Kind::MainMeter, 24);
    event(Kind::Swr, 4);
    event(Kind::Alc, 15);
    run_with_messages(400);
    check_picture("SSB_transmit", what + ": on air");
    event(Kind::Rx);
    event(Kind::MainMeter, 21);
    ssb_again();
}

// The field with the frequencies, from below the function row to the line of a strip
std::vector<uint16_t> field_picture() {
    const auto all = picture();
    const auto row = [&](float y) { return all.begin() + px(y) * ui::kScreenWidthPx; };
    return {row(ui::main_layout::kTopPanelHeight + 12), row(ui::main_layout::kBottomRowY)};
}

void test_strips_have_room_below_the_frequencies() {
    choose(radio_key_names_shown_subject, KeyNamesShown::Off);
    run_with_messages(200);
    const auto without_strip = field_picture();
    tap(BottomKey::Mode);
    run_with_messages(500);
    const auto field = field_picture();
    check(field == without_strip, "the frequencies move when a strip opens");
    const auto last_lit = std::find_if(field.rbegin(), field.rend(), [](uint16_t pixel) { return pixel != 0; });
    const int room = static_cast<int>(last_lit - field.rbegin()) / ui::kScreenWidthPx;
    check(room >= (ui::kWide ? 18 : 12), "the strip is " + std::to_string(room) + " pixels below the frequencies");
    tap(kClose.x, kClose.y);
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    run_with_messages(200);
}

void test_key_names_behind_a_strip() {
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    run_with_messages(200);
    tap(BottomKey::Mode);
    run_with_messages(500);
    choose(radio_key_names_shown_subject, KeyNamesShown::PressAndHold);
    check_picture("Choose_mode", "another choice of the names while a strip is open");
    tap(kClose.x, kClose.y);
    check_picture("SSB_receive", "what the strip covered is new too");
}

// ---- Functions

void test_functions_are_only_shown(const std::string &what) {
    check_picture("SSB_receive", what + ": functions without touch");
    for (const FunctionKey key : {FunctionKey::Vox, FunctionKey::Xvtr, FunctionKey::Proc, FunctionKey::Preamp, FunctionKey::Attenuator,
                                  FunctionKey::Notch, FunctionKey::NoiseReduction, FunctionKey::NoiseBlanker}) {
        check_sends(key, "", what + ": function " + std::to_string(static_cast<int>(key)));
        check(!strip_open(), what + ": a function that is only shown opens a strip");
    }
    for (const BottomKey key : {BottomKey::Split, BottomKey::Rit, BottomKey::Xit}) {
        check_sends(key, "", what + ": key " + std::to_string(static_cast<int>(key)));
    }
    check_picture("SSB_receive", what + ": after touches that do nothing");

    check_sends(FunctionKey::Tuner, "", what + ": AT");
    check(strip_open(), what + ": AT still opens its strip");
    check_picture("Choose_tuner", what + ": the strip of the tuner");
    close_strip();
    check_sends(BottomKey::Data, "DA1;DA;PR;SH;SL;", what + ": DATA is no function");
    ssb_again();
    for (const BottomKey key : {BottomKey::Mode, BottomKey::Band, BottomKey::Agc}) {
        tap(key);
        run_with_messages(500);
        check(strip_open(), what + ": MODE, BAND and AGC still open");
        close_strip();
    }
    open_filter();
    close_strip();
    ssb_again();
}

void test_functions() {
    choose(radio_function_touch_subject, FunctionTouch::ShowOnly);
    test_functions_are_only_shown("three meters");
    choose(radio_key_names_shown_subject, KeyNamesShown::PressAndHold);
    test_functions_are_only_shown("press + hold");
    choose(radio_key_names_shown_subject, KeyNamesShown::Off);
    choose(radio_meters_at_top_subject, MetersAtTop::OneLarge);
    test_functions_are_only_shown("one large meter, names off");
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    choose(radio_meters_at_top_subject, MetersAtTop::Three);
    choose(radio_function_touch_subject, FunctionTouch::TouchKeys);
    check_picture("SSB_receive", "functions are touch keys again");
    check_sends(FunctionKey::Vox, "VX1;VX;", "VOX as a touch key");
    ssb_again();
}

void test_nothing_grows() {
    const auto round = [] {
        for (const KeyNamesShown names : {KeyNamesShown::Off, KeyNamesShown::PressAndHold, KeyNamesShown::Press}) {
            choose(radio_key_names_shown_subject, names);
            run_with_messages(200);
        }
    };
    for (int i = 0; i < 3; i++) round();
    const size_t before = heap_used();
    for (int i = 0; i < 30; i++) round();
    const long grown = static_cast<long>(heap_used()) - static_cast<long>(before);
    check(grown <= 1024, "other choices take " + std::to_string(grown) + " bytes");
}

}  // namespace

int main() {
    start_receiving();
    test_key_names(KeyNamesShown::PressAndHold, "press + hold");
    test_key_names(KeyNamesShown::Off, "names off");
    test_key_names(KeyNamesShown::Press, "press");
    test_strips_have_room_below_the_frequencies();
    test_key_names_behind_a_strip();
    test_functions();
    test_nothing_grows();
    return result();
}

// What the user chose for the main screen, changed while it works
#include "model/growth.h"
#include "model/main_view_filter_bench.h"

namespace {

using ui::FunctionTouch;
using ui::KeyNamesShown;
using ui::LargeFilterOpens;
using ui::MetersAtTop;

constexpr unsigned kMostInOnePicture = ui::kWide ? 55'000 : 20'000;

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

// ---- Large filter

// Without the large filter the turned value is a text, on receive and beside every arrangement of the meters
void test_knobs_are_a_text(const std::string &what) {
    turn(radio_sl_filter_subject, 3);
    check_picture("Turn_low_cut_as_text", what + ": a knob for the low cut");
    run_with_messages(2200);
    check_picture("SSB_receive", what + ": the text goes away");

    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 20);
    run_with_messages(1500);
    take_sent();
    console("UINF040;");
    check_picture("Turn_notch_as_text", what + ": the notch that ARCI announces");
    console("UIMN0;");
    check(take_sent().empty(), what + ": a knob makes the display send something");
    ssb_again();

    turn(radio_sl_filter_subject, 1);  // The first step also makes the text, once
    unsigned most = 0;
    for (int i = 0; i < 30; i++) {
        set(radio_sl_filter_subject, i % 8);
        most = std::max(most, largest_picture(100));
    }
    std::printf("%s: a step of a knob draws at most %u pixels in a picture\n", what.c_str(), most);
    check(most <= kMostInOnePicture, what + ": a step of a knob draws " + std::to_string(most) + " pixels");
    ssb_again();
}

void test_notch_strip(const std::string &what) {
    open_notch();
    check_picture("Choose_notch", what + ": NOTCH opens its strip");
    touch(kManual);
    check(take_sent().starts_with("NT20;NT;BP;"), what + ": MAN");
    set(radio_notch_freq_subject, 40);
    run_with_messages(200);
    take_sent();
    touch(kPlus);
    run_with_messages(300);
    const std::string sent = take_sent();
    check(sent.starts_with("BP041;"), what + ": + sends " + sent);
    close_strip();
    ssb_again();
}

void test_large_filter_by_tap() {
    choose(radio_large_filter_opens_subject, LargeFilterOpens::ByTap);
    test_knobs_are_a_text("tap only");
    test_notch_strip("tap only");
    open_filter();
    check_picture("Filter_by_touch", "tap only: a tap opens the large filter");
    turn(radio_sl_filter_subject, 3);
    check_picture("Filter_by_touch", "tap only: a knob in the open filter marks its edge", "", filter_is(200, 2800, "2.6k", FilterHandle::LowCut));
    close_strip();
    ssb_again();
}

void test_no_large_filter() {
    choose(radio_large_filter_opens_subject, LargeFilterOpens::Never);
    test_knobs_are_a_text("no large filter");
    test_notch_strip("no large filter");

    constexpr ui::Point kB = {ui::kWidth / 2, 425}, kA = {100, 425};
    const auto open = [] {
        touch({large_meter() ? ui::top_layout::half::kRightX + 40 : ui::top_layout::kFilterX + 40, 50});
        run_with_messages(500);
    };
    open();
    check(take_sent().empty(), "the strip with A and B sends something when it opens");
    check_picture("Choose_filter", "no large filter: a tap opens a strip with A and B");
    touch(kB);
    std::string sent = take_sent();
    check(sent == "FL2;FL;SH;SL;", "B sends " + sent);
    check(!strip_open(), "B closes the strip");
    open();
    touch(kA);
    sent = take_sent();
    check(sent == "FL1;FL;SH;SL;", "A sends " + sent);
    check(!strip_open(), "A closes the strip");
    ssb_again();

    // The console goes on with its value behind this strip, and the notch it has open is not the one of the strip
    open();
    set(radio_notch_subject, 2);
    set(radio_notch_freq_subject, 40);
    run_with_messages(300);
    console("UINF040;");
    take_sent();
    touch(kClose);
    check(take_sent().empty(), "CLOSE takes the notch from the console");
    console("UIMN0;");
    ssb_again();

    set(radio_lock_subject, 1);
    open();
    touch(kB);
    check(take_sent().empty() && (!strip_open() || lv_subject_get_int(&radio_filter_subject) == 1), "locked, B is sent");
    close_strip();
    ssb_again();
}

void test_large_filter() {
    for (const MetersAtTop meters : {MetersAtTop::Three, MetersAtTop::OneLarge}) {
        choose(radio_meters_at_top_subject, meters);
        ssb_again();
        test_large_filter_by_tap();
        test_no_large_filter();
    }
    choose(radio_meters_at_top_subject, MetersAtTop::Three);

    // Another choice while it is open
    choose(radio_large_filter_opens_subject, LargeFilterOpens::ByKnobOrTap);
    turn(radio_sl_filter_subject, 3);
    check_picture("Turn_low_cut", "knob or tap: a knob opens it");
    choose(radio_large_filter_opens_subject, LargeFilterOpens::ByTap);
    check_picture("Turn_low_cut_as_text", "another choice while a knob has it open");
    choose(radio_large_filter_opens_subject, LargeFilterOpens::ByKnobOrTap);
    ssb_again();
    check_picture("SSB_receive", "all choices are back");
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
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    test_large_filter();
    test_functions();
    test_nothing_grows();
    return result();
}

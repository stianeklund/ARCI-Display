// What the user chose for the main screen, changed while it works
#include "model/main_view_bench.h"

#include "model/growth.h"

namespace {

using ui::KeyNamesShown;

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
    test_key_names_behind_a_strip();
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    test_nothing_grows();
    return result();
}

// What the user chose for the main screen, changed while it works
#include "model/growth.h"
#include "model/main_view_filter_bench.h"

namespace {

using ui::FunctionTouch;
using ui::KeyNamesShown;
using ui::MetersAtTop;
using ui::SecondVfoShown;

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

// ---- The second VFO

using Pixels = std::vector<uint16_t>;

// Without the clock, which goes on
Pixels screen_now() {
    Pixels all = picture();
    for (int y = 0; y < px(ui::main_layout::kFirstLineY * 2); y++) {
        for (int x = 0; x < ui::kScreenWidthPx; x++) {
            if (in_clock(x, y)) all[static_cast<size_t>(y) * ui::kScreenWidthPx + x] = 0;
        }
    }
    return all;
}

// What changed was drawn completely, and what went away was wiped out
void check_nothing_left(const std::string &what) {
    const Pixels shown = screen_now();
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    const Pixels drawn_again = screen_now();
    int wrong = 0;
    for (size_t i = 0; i < shown.size(); i++) wrong += shown[i] != drawn_again[i];
    check(wrong == 0, what + ": " + std::to_string(wrong) + " pixels are left from before");
}

void check_second(const char *state, const std::string &what) {
    run_with_messages(200);
    check_nothing_left(what);
    check_picture(state, what);
}

bool in_second_line(int x, int y) {  // The frequency, its letter and the frame around it
    return y > px(ui::main_layout::kTopPanelHeight + 110) && y < px(ui::main_layout::kBottomRowY) && x > px(ui::kWidth / 2 - 80);
}

int changed_in_second_line(const Pixels &a, const Pixels &b, bool inside) {
    int count = 0;
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i] == b[i]) continue;
        const int x = static_cast<int>(i) % ui::kScreenWidthPx, y = static_cast<int>(i) / ui::kScreenWidthPx;
        count += in_second_line(x, y) == inside;
    }
    return count;
}

// The lamp and the frequency change in one picture, whatever changes the split
void check_changes_together(const std::string &what, uint32_t ms) {
    const Pixels before = screen_now();
    for (uint32_t i = 0; i < ms; i++) {
        s_message = true;
        sim_run(1);
        const Pixels now = screen_now();
        const bool lamp = changed_in_second_line(before, now, false) > 0, frequency = changed_in_second_line(before, now, true) > 0;
        if (!lamp && !frequency) continue;
        check(lamp && frequency, what + (lamp ? ": SPLIT changes first" : ": the frequency changes first"));
        return;
    }
    check(false, what + " changes nothing");
}

void test_split_shows_the_second(const std::string &what) {
    frequencies(14'195'000, 14'202'300);
    run_with_messages(1500);
    check_second("SSB_receive", what + ": split off");
    frequencies(14'195'000, 14'202'300, true);
    check_changes_together(what + ": split on by the radio", 100);
    check_second("Split_pile_up", what + ": split on by the radio");
    event(Kind::Tx);
    check_second("Split_transmit", what + ": on air in split");
    event(Kind::Rx);
    check_second("Split_pile_up", what + ": receiving again");
    frequencies(14'195'000, 14'202'300);
    check_changes_together(what + ": split off by the radio", 100);
    check_second("SSB_receive", what + ": split off by the radio");

    take_sent();
    const ui::Point split = place_of(BottomKey::Split);
    finger(true, split, 0);
    check_changes_together(what + ": a tap on SPLIT", 100);
    finger(false, split, 35);
    check_second("Split_pile_up", what + ": a tap on SPLIT, before the answer");
    run_with_messages(1200);
    check_second("SSB_receive", what + ": a split that the radio did not switch on");
    tap(BottomKey::Split);
    frequencies(14'195'000, 14'202'300, true);
    run_with_messages(1500);
    check_second("Split_pile_up", what + ": split after the answer");
    tap(BottomKey::Split);
    check_second("SSB_receive", what + ": split off by a tap, before the answer");
    frequencies(14'195'000, 14'202'300);
    run_with_messages(1500);
    check_second("SSB_receive", what + ": split off after the answer");
}

void test_second_in_tf_set() {
    radio::VfoState state = {.a_hz = 14'195'000, .b_hz = 14'202'300, .transmit = radio::Vfo::B, .split = true, .split_known = true};
    state.tf_set = true;
    post(radio_vfo_consolidated_subject, state);
    const auto other_way = [](MainScreenState &wanted) {
        std::swap(wanted.field.main_hz, wanted.field.second_hz);
        std::swap(wanted.field.main_vfo, wanted.field.second_vfo);
    };
    run_with_messages(200);
    check_nothing_left("TF-SET in split");
    check_picture("Split_pile_up", "TF-SET in split shows both, the transmit frequency large", "", other_way);
    state.split = false;
    state.transmit = radio::Vfo::A;
    post(radio_vfo_consolidated_subject, state);
    check_second("SSB_receive", "TF-SET without split");
    ssb_again();
}

void test_second_before_split_is_known() {
    post(radio_vfo_consolidated_subject, radio::VfoState{.a_hz = 14'195'000, .b_hz = 14'200'000});
    const auto not_known = [](MainScreenState &wanted) { wanted.field.shifts.split = wanted.bottom.shifts.split = std::nullopt; };
    run_with_messages(200);
    check_picture("SSB_receive", "the split is not known yet", "", not_known);
    choose(radio_second_vfo_shown_subject, SecondVfoShown::Always);
    run_with_messages(200);
    check_picture("SSB_receive", "always, and the split is not known yet", "", not_known);
    choose(radio_second_vfo_shown_subject, SecondVfoShown::InSplit);
    ssb_again();
}

void test_second_on_a_channel(const std::string &what) {
    radio::VfoState state = {.a_hz = 14'195'000, .b_hz = 14'200'000, .memory_hz = 51'810'000, .receive = radio::Vfo::Memory,
                             .transmit = radio::Vfo::Memory, .split_known = true, .memory_channel = 12};
    memory_channel_data_t answer = {};
    answer.valid = true;
    answer.channel = 12;
    std::snprintf(answer.name, sizeof answer.name, "RV48");
    ssb_again();
    const Pixels before = screen_now();
    post(radio_vfo_consolidated_subject, state);
    post(radio_memory_channel_subject, answer);
    run_with_messages(200);
    check_nothing_left(what + ": the channel");
    check_picture("SSB_receive", what + ": the name of the channel", "", [](MainScreenState &wanted) {
        const ui::FieldData channel = field_state("Memory_channel");
        wanted.field.main_hz = channel.main_hz;
        wanted.field.memory_channel = channel.memory_channel;
        wanted.field.memory_name = channel.memory_name;
        wanted.field.main_vfo = 'M';
        wanted.bottom.band = "6 m";
    });
    const Pixels without_split = screen_now();
    state.split = true;  // Received on the channel, transmitted on a VFO
    post(radio_vfo_consolidated_subject, state);
    post(radio_memory_channel_subject, answer);
    run_with_messages(200);
    check_nothing_left(what + ": the channel in split");
    check(changed_in_second_line(without_split, screen_now(), true) == 0, what + ": the name stays in split");
    ssb_again();
    check(screen_now() == before, what + ": after the channel");
}

void test_second_is_all_that_changes(const std::string &what) {
    ssb_again();
    const Pixels hidden = screen_now();
    choose(radio_second_vfo_shown_subject, SecondVfoShown::Always);
    sim_run(50);
    const Pixels shown = screen_now();
    check(changed_in_second_line(hidden, shown, true) > 0, what + ": the choice works at once");
    check(changed_in_second_line(hidden, shown, false) == 0, what + ": something else moves");
    check_second("SSB_receive", what + ": always, split off");
    frequencies(14'195'000, 14'202'300, true);
    check_second("Split_pile_up", what + ": always, split on");
    event(Kind::Tx);
    check_second("Split_transmit", what + ": always, on air in split");
    event(Kind::Rx);
    test_second_on_a_channel(what + ", always");
    check_second("SSB_receive", what + ": always, split off again");
    choose(radio_second_vfo_shown_subject, SecondVfoShown::InSplit);
    sim_run(50);
    check(screen_now() == hidden, what + ": the other choice takes it away at once");
}

void test_second_vfo() {
    const std::pair<KeyNamesShown, const char *> kNames[] = {
        {KeyNamesShown::Press, "press"}, {KeyNamesShown::PressAndHold, "press + hold"}, {KeyNamesShown::Off, "names off"}};
    for (const auto &[names, what] : kNames) {
        choose(radio_key_names_shown_subject, names);
        ssb_again();
        test_split_shows_the_second(what);
        test_second_on_a_channel(what);
        test_second_is_all_that_changes(what);
    }
    choose(radio_key_names_shown_subject, KeyNamesShown::Press);
    ssb_again();
    test_second_in_tf_set();
    test_second_before_split_is_known();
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
    test_second_vfo();
    test_functions();
    test_nothing_grows();
    return result();
}

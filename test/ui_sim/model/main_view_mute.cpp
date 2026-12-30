// MUTE in every arrangement of the main screen, in a build with the client of a radio unit, which has the waterfall.
#include "model/main_view_bench.h"
#include "remote/remote_client.h"

namespace {

// The picture of the screen, without the clock
std::vector<uint16_t> without_clock() {
    run_with_messages(100);
    lv_obj_invalidate(s_screen);
    sim_refresh_us();
    std::vector<uint16_t> shown = picture();
    for (int y = 0; y < ui::kScreenHeightPx; y++) {
        for (int x = 0; x < ui::kScreenWidthPx; x++) {
            if (in_clock(x, y)) shown[static_cast<size_t>(y) * ui::kScreenWidthPx + x] = 0;
        }
    }
    return shown;
}

// Turns the RF gain with this AF gain, and gives the picture with the turned value on it
std::vector<uint16_t> rf_turned(int af) {
    set(radio_af_gain_subject, af);
    run_with_messages(2500);
    set(radio_rf_gain_subject, 254);
    set(radio_rf_gain_subject, 253);
    std::vector<uint16_t> shown = without_clock();
    set(radio_rf_gain_subject, 255);
    return shown;
}

// MUTE stands while the AF gain is 0. Only beside three meters does a turned value take its place
void test_mute(ui::MetersAtTop meters, ui::KeyNamesShown names, ui::Waterfall waterfall) {
    choose(radio_meters_at_top_subject, meters);
    choose(radio_key_names_shown_subject, names);
    choose(radio_waterfall_subject, waterfall);
    const std::string how = "meters " + std::to_string(static_cast<int>(meters)) + ", names " +
                            std::to_string(static_cast<int>(names)) + ", waterfall " + std::to_string(static_cast<int>(waterfall));
    set(radio_af_gain_subject, 115);
    run_with_messages(2500);
    check_picture("SSB_receive", how + ": not muted");
    set(radio_af_gain_subject, 0);
    check_picture("AF_gain_muted", how + ": AF turned to 0", "", [](MainScreenState &s) { s.top.muted = true; });
    run_with_messages(2500);
    check_picture("Muted", how + ": MUTE");

    const bool place_taken = meters == ui::MetersAtTop::Three && waterfall != ui::Waterfall::Large;
    const std::vector<uint16_t> muted = rf_turned(0), sounding = rf_turned(115);
    check((muted == sounding) == place_taken,
          how + (place_taken ? ": MUTE stays under a turned value" : ": MUTE goes while a value is turned"));
    run_with_messages(2500);
}

}  // namespace

int main() {
    start_receiving();
    for (const auto meters : {ui::MetersAtTop::Three, ui::MetersAtTop::OneLarge}) {
        for (const auto names : {ui::KeyNamesShown::Press, ui::KeyNamesShown::TouchKey}) {
            for (const auto waterfall : {ui::Waterfall::Off, ui::Waterfall::Small, ui::Waterfall::Large}) {
                test_mute(meters, names, waterfall);
            }
        }
    }
    return result();
}

void remote_observe(lv_observer_cb_t, lv_obj_t *) {}
ui::RemoteStatus remote_status() { return {.state = ui::RemoteState::Connected}; }
void remote_follow_arci(bool, bool) {}
void remote_listen(uint16_t, uint16_t) {}
void remote_listen_off() {}
bool cat_take_arci_started(void) { return false; }

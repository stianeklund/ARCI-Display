#include "remote/remote_cw.h"

#include <algorithm>

#include "lvgl.h"
#include "radio/radio_subjects.h"
#include "remote/remote_client.h"

namespace {
// Neither waits for the other: a radio may tell only one of them. The client keeps what it had for the one not known
void hand_over(lv_observer_t *, lv_subject_t *) {
    const int speed_wpm = std::max<int>(lv_subject_get_int(&radio_cw_speed_subject), 0);
    const int pitch_hz = std::max<int>(lv_subject_get_int(&radio_cw_pitch_hz_subject), 0);
    if (speed_wpm > 0 || pitch_hz > 0) remote_set_cw(speed_wpm, pitch_hz);
}
}  // namespace

void remote_cw_follow() {
    lv_subject_add_observer(&radio_cw_speed_subject, hand_over, nullptr);
    lv_subject_add_observer(&radio_cw_pitch_hz_subject, hand_over, nullptr);
}

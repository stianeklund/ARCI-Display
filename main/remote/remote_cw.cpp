#include "remote/remote_cw.h"

#include "lvgl.h"
#include "radio/radio_subjects.h"
#include "remote/remote_client.h"

namespace {
// The client takes both together, so the first of the two waits for the other one
void hand_over(lv_observer_t *, lv_subject_t *) {
    const int speed_wpm = lv_subject_get_int(&radio_cw_speed_subject);
    const int pitch_hz = lv_subject_get_int(&radio_cw_pitch_hz_subject);
    if (speed_wpm > 0 && pitch_hz > 0) remote_set_cw(speed_wpm, pitch_hz);
}
}  // namespace

void remote_cw_follow() {
    lv_subject_add_observer(&radio_cw_speed_subject, hand_over, nullptr);
    lv_subject_add_observer(&radio_cw_pitch_hz_subject, hand_over, nullptr);
}

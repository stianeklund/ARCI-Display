// The client of the radio unit, as the screens use it. Only a build with the client (remote_built.h) calls this:
// the firmware then has remote_rrc.cpp, the simulator a made-up client. LVGL task only.
#pragma once

#include "lvgl.h"
#include "settings/remote_data.h"

// The status as the client last told it, and the settings and profiles as they are stored
void remote_read(ui::RemoteData &data);
// Asks the client for its status. For when a page opens: an event can be lost
void remote_refresh_status();
// The status alone, as the client last told it
ui::RemoteStatus remote_status();
// Calls back at once, and then whenever the status is told, as long as owner lives
void remote_observe(lv_observer_cb_t callback, lv_obj_t *owner);

// false: the client does not do it
bool remote_connect(bool on);
void remote_set(ui::RemoteSetting setting, int value);
// What is heard of ARCI, about once a second, so that it gets the TX time limit. started: it has just started
void remote_follow_arci(bool heard, bool started);
// These two need the connection to be off. password nullptr: the stored one stays
bool remote_select_profile(int index);
bool remote_save_profile(int index, const ui::RemoteProfile &profile, const char *password);

// The CW speed and pitch of the radio, for the keyer and the sidetone of the display. 0: not known
void remote_set_cw(int speed_wpm, int pitch_hz);

// The listening filter in the sound of the display, see radio/listening_filter.h
void remote_listen(uint16_t low_hz, uint16_t high_hz);
void remote_listen_off();
// Who hears it: the speaker, the PC over USB, both or neither
void remote_listen_outputs(bool speaker, bool usb);

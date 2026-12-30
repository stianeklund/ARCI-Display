#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_event.h"
#include "rrc_client_settings.h"
#include "rrc_client_sound.h"
#include "rrc_client_status.h"
#include "sdkconfig.h"

// OpenRRC client of the ESP32-P4 display: a paddle or a straight key on the header gives a sidetone in the speaker,
// and with a radio unit set up the board is its control unit. Only built with CONFIG_RRC_CLIENT.
// `i2c_bus` is the bus of the audio codec. Call once, after WiFi was started.
esp_err_t rrc_client_start(i2c_master_bus_handle_t i2c_bus);

// From any task, without waiting. ESP_ERR_INVALID_STATE if the client does not run, and for connect also if the
// selected profile has no host
esp_err_t rrc_client_connect();
esp_err_t rrc_client_disconnect();

// The stored settings, from any task once rrc_client_start() has returned, ESP_ERR_INVALID_STATE before. A change is
// written to flash by itself, about a second later and not while PTT or a key is active.
esp_err_t rrc_client_read_settings(rrc::CommonSettings *settings);
// ESP_ERR_INVALID_ARG for a value outside rrc::setting_range(). Speaker volume, sidetone volume and pitch, key delay,
// paddle reverse, the KEY jack, microphone gain, transmit time limit and the sidetone to the PC hold at once, also in a
// call; the jitter buffer from the next call
esp_err_t rrc_client_set(rrc::Setting setting, int value);
// ESP_ERR_INVALID_ARG for an index of rrc::kProfiles or more
esp_err_t rrc_client_read_profile(size_t index, rrc::Profile *profile);
// These two also return ESP_ERR_INVALID_STATE unless the client is idle: while a connection is wanted or up, also
// after a wrong password, until rrc_client_disconnect(). So PTT cannot end up at another radio.
// ESP_ERR_INVALID_ARG for a text with control characters, a host with spaces, a user with a quotation mark, a port 0
// or a password of more than rrc::kPasswordMax characters
esp_err_t rrc_client_write_profile(size_t index, const rrc::ProfileUpdate &update);
esp_err_t rrc_client_select_profile(size_t index);

// The CW speed and pitch the radio reports, for the keyer and the sidetone. Speed 4 to 60, limited to the keyer's 10
// to 40; pitch 300 to 1200 Hz; 0 for one the radio has not told; ESP_ERR_INVALID_ARG otherwise. Until the radio has
// told, the options of the menu hold. A sidetone pitch set with rrc_client_set() goes before the radio's
esp_err_t rrc_client_set_cw(uint8_t speed_wpm, uint16_t pitch_hz);

// From any task
rrc::ConnectionStatus rrc_client_status();

// From any task: how much of the radio's sound was lost in the last minute of the call, late frames included, in
// tenths of a percent (0 to 1000). Nothing out of a call, and while too little is sent to judge, as when muted. Not
// part of the status, and no event tells of a change
std::optional<uint16_t> rrc_client_audio_loss();

// The listening filter: of the radio's sound only the part from low_hz to high_hz is heard, in the speaker, the PC or
// both, see rrc_client_set_listen_outputs(). The radio's own filter, the sound of rrc_client_sound_read() and the
// sidetone stay as they are. From any task but the audio task, also before there is a connection; it holds over calls
// and profile changes, and may change while sound plays. ESP_ERR_INVALID_ARG, and no change, for edges outside 50 to
// 5000 Hz or less than 50 Hz apart
#if CONFIG_RRC_CLIENT
esp_err_t rrc_client_set_listen_filter(uint16_t low_hz, uint16_t high_hz);
void rrc_client_listen_filter_off();  // As at start
// Who hears the sound through the listening filter while it is on: the speaker, the PC's sound card, both or neither.
// As at start the speaker alone. From any task, also before there is a connection; a change fades over in 10 ms
void rrc_client_set_listen_outputs(bool speaker, bool pc);
#else
inline esp_err_t rrc_client_set_listen_filter(uint16_t, uint16_t) { return ESP_ERR_NOT_SUPPORTED; }
inline void rrc_client_listen_filter_off() {}
inline void rrc_client_set_listen_outputs(bool, bool) {}
#endif

// The sound of one source, mono at 48 kHz, collected from this call on until it is closed; open() again for another
// source. All of these from one task. ESP_ERR_NO_MEM if the first open finds no internal RAM for the buffer of 8 KB
esp_err_t rrc_client_sound_open(rrc::SoundSource source);
void rrc_client_sound_close();
// The reader stops for a while: what no longer fits until its next read is not counted as dropped
void rrc_client_sound_rest();
// What came since the last call, at most max samples. Returns how many. A buffer of 85 ms: after a longer pause the
// old sound is dropped
size_t rrc_client_sound_read(int16_t *samples, size_t max);
// Samples dropped since start because they were not read in time
uint32_t rrc_client_sound_dropped();

// Called every 10 s from the client's report task, which may wait for the console. From any task
void rrc_client_set_report_hook(void (*hook)(const rrc::AudioCounters &));

// Posted to the default event loop at each change of the status, with the rrc::ConnectionStatus as data. A post that
// does not fit into the loop's queue is lost, so read rrc_client_status() for what holds now. Handlers run above the
// engine and audio tasks: pass the news on and return.
ESP_EVENT_DECLARE_BASE(RRC_CLIENT_EVENT);
inline constexpr int32_t RRC_CLIENT_EVENT_STATUS = 0;

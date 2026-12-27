/* The radio unit of the tests: the complete OpenRRC program on a simulated board, with a small TS-480 on COM0.
 * Program mode 20, role radio unit, address 10.0.0.2. */
#ifndef RRC_TEST_RADIO_UNIT_H
#define RRC_TEST_RADIO_UNIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum radio_unit_socket { RADIO_UNIT_SIP = 0, RADIO_UNIT_RTP = 1, RADIO_UNIT_RADIO = 2 };
enum { RADIO_UNIT_HEARD_MAX = 24000 };  /* A second at the highest rate */

struct radio_unit_io {
    void *ctx;
    void (*send)(void *ctx, enum radio_unit_socket socket, const uint8_t ip[4], uint16_t port, const uint8_t *data,
                 size_t len);
};

struct radio_unit;

struct radio_unit *radio_unit_create(const char *password, const struct radio_unit_io *io);
void radio_unit_destroy(struct radio_unit *u);
/* Power cycle of the unit: the TS-480 stays as it is */
void radio_unit_restart(struct radio_unit *u);

void radio_unit_tick_ms(struct radio_unit *u);
void radio_unit_receive(struct radio_unit *u, enum radio_unit_socket socket, const uint8_t ip[4], uint16_t port,
                        const uint8_t *data, size_t len);

/* The unit's "Audio quality" setting, 0..13: it decides the coding of what the unit sends and plays. Set during a call
 * it takes effect at once, as from the unit's console */
void radio_unit_set_audio_quality(struct radio_unit *u, unsigned quality);
/* Of the unit's audio input and output, which follow its coding */
unsigned radio_unit_rate_hz(const struct radio_unit *u);

/* A sine at the unit's audio input, the receive audio of the radio. 0 Hz is silence */
void radio_unit_set_tone(struct radio_unit *u, unsigned hz, int amplitude);
/* The latest `count` samples of the unit's audio output, the microphone input of the radio */
void radio_unit_heard(const struct radio_unit *u, int16_t *out, size_t count);

/* The unit's "RTP Tx mode": Normal sends keep-alives only while it transmits, Continuous goes on with the sound */
void radio_unit_set_continuous_audio(struct radio_unit *u, bool on);
/* TX commands, in any case of letters, that the TS-480 ever received */
unsigned radio_unit_tx_commands(const struct radio_unit *u);

/* The unit's "Keyer operates PTT" setting. The unit restarts for it */
void radio_unit_set_keyer_ptt(struct radio_unit *u, bool on);
bool radio_unit_ptt(const struct radio_unit *u); /* PTT output towards the radio */
bool radio_unit_key(const struct radio_unit *u); /* Key output */
int radio_unit_call_state(const struct radio_unit *u);
void radio_unit_hang_up(struct radio_unit *u);
/* The unit's saved "Audio stream" option switched off */
void radio_unit_set_audio_off(struct radio_unit *u, bool off);
bool radio_unit_radio_powered(const struct radio_unit *u);
/* CAT commands the TS-480 received, as one string, and forgets them */
const char *radio_unit_take_cat(struct radio_unit *u);
/* The TS-480 sends this by itself */
void radio_unit_cat_from_radio(struct radio_unit *u, const char *text);
/* Every log line of the program goes to stdout */
void radio_unit_verbose(struct radio_unit *u, bool on);

#ifdef __cplusplus
}
#endif
#endif

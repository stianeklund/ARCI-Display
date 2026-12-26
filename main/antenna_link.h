#pragma once

#include "esp_err.h"
#include <stdint.h>

/**
 * Runs the antenna server connection in its own task. Starting, stopping, reconnecting
 * and sending can each wait for seconds on the network, so callers only state what they
 * want: every function here returns at once and may be called from any task.
 */
esp_err_t antenna_link_init(void);

/** The user's "Enable" switch. The connection runs while enabled and the network is up. */
void antenna_link_set_enabled(bool enabled);

/** Called when an IP address is gained or lost. */
void antenna_link_set_network_up(bool up);

/**
 * Select an antenna (1-8). It is sent within a second or not at all, and not while switching is
 * not allowed: long after the tap it could hit a transmission. When it is not sent,
 * radio_antenna_not_switched_subject changes, and a reconnection is started if needed.
 */
void antenna_link_select(uint8_t antenna_id);

/** Whether the radio is known not to transmit. Asked again just before an antenna is sent. */
void antenna_link_allow_switching(bool allowed);

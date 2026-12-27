#pragma once

#include <cstdint>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_event.h"
#include "rrc_client_status.h"

// OpenRRC client of the ESP32-P4 display: a paddle or a straight key on the header gives a sidetone in the speaker,
// and with a radio unit set up the board is its control unit. Only built with CONFIG_RRC_CLIENT.
// `i2c_bus` is the bus of the audio codec. Call once, after WiFi was started.
esp_err_t rrc_client_start(i2c_master_bus_handle_t i2c_bus);

// From any task, without waiting. ESP_ERR_INVALID_STATE if no radio unit is set up
esp_err_t rrc_client_connect();
esp_err_t rrc_client_disconnect();

// From any task
rrc::ConnectionStatus rrc_client_status();

// Posted to the default event loop at each change of the status, with the rrc::ConnectionStatus as data. A post that
// does not fit into the loop's queue is lost, so read rrc_client_status() for what holds now. Handlers run above the
// engine and audio tasks: pass the news on and return.
ESP_EVENT_DECLARE_BASE(RRC_CLIENT_EVENT);
inline constexpr int32_t RRC_CLIENT_EVENT_STATUS = 0;

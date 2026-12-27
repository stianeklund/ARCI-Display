#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

// OpenRRC client of the ESP32-P4 display. So far only local keying: a paddle or a straight key on the header
// gives a sidetone in the speaker. `i2c_bus` is the bus of the audio codec. Call once.
esp_err_t rrc_client_start(i2c_master_bus_handle_t i2c_bus);

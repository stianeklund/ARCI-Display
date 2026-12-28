// The client of the radio unit on the board. Only in a build with CONFIG_RRC_CLIENT.
#pragma once

#include "driver/i2c_master.h"

// Starts the client and tells the screens of its status. `i2c_bus` is the bus of the audio codec. Once, after the
// WiFi and the UI were started
void remote_start(i2c_master_bus_handle_t i2c_bus);

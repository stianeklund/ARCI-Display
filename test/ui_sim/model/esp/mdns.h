// The names of the network. The test that needs it has its own
#pragma once

#include "esp_err.h"

esp_err_t mdns_init(void);
void mdns_free(void);

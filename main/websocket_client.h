#pragma once

#include "esp_err.h"
#include "esp_websocket_client.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WS_CLIENT_STATE_DISCONNECTED,
    WS_CLIENT_STATE_CONNECTING,
    WS_CLIENT_STATE_CONNECTED,
    WS_CLIENT_STATE_ERROR
} ws_client_state_t;

esp_err_t websocket_client_init(void);

esp_err_t websocket_client_start(void);

esp_err_t websocket_client_stop(void);

esp_err_t websocket_client_cleanup(void);

// It is sent within timeout_ms or not at all
esp_err_t websocket_client_select_antenna(const char *radio, uint8_t antenna_id, uint32_t timeout_ms);

esp_err_t websocket_client_get_status(void);

esp_err_t websocket_client_get_relay_names(void);

esp_err_t websocket_client_subscribe_events(void);

// Defaults to radio "A"
esp_err_t websocket_client_select_antenna_default(uint8_t antenna_id, uint32_t timeout_ms);

bool websocket_client_is_connected(void);

esp_err_t websocket_client_trigger_reconnection(void);

#ifdef __cplusplus
}
#endif
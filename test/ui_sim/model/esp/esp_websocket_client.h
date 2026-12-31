// What websocket_client.cpp uses of the component. Only its own test defines the functions: there is no network
#pragma once

#include <cstddef>
#include <cstdint>

#include "esp_err.h"

using esp_event_base_t = const char *;
using esp_event_handler_t = void (*)(void *, esp_event_base_t, int32_t, void *);
using esp_websocket_client_handle_t = struct esp_websocket_client *;

enum {
    WEBSOCKET_EVENT_ANY = -1,
    WEBSOCKET_EVENT_ERROR,
    WEBSOCKET_EVENT_CONNECTED,
    WEBSOCKET_EVENT_DISCONNECTED,
    WEBSOCKET_EVENT_DATA,
    WEBSOCKET_EVENT_CLOSED,
    WEBSOCKET_EVENT_FINISH,
};
enum {
    WEBSOCKET_ERROR_TYPE_NONE,
    WEBSOCKET_ERROR_TYPE_TCP_TRANSPORT,
    WEBSOCKET_ERROR_TYPE_PONG_TIMEOUT,
    WEBSOCKET_ERROR_TYPE_HANDSHAKE,
    WEBSOCKET_ERROR_TYPE_SERVER_CLOSE,
};

struct esp_websocket_error_codes_t {
    int error_type, esp_transport_sock_errno, esp_tls_last_esp_err, esp_ws_handshake_status_code;
};
struct esp_websocket_event_data_t {
    const char *data_ptr;
    int data_len;
    uint8_t op_code;
    esp_websocket_error_codes_t error_handle;
};
// In the order of the component
struct esp_websocket_client_config_t {
    const char *uri;
    bool disable_auto_reconnect, enable_close_reconnect;
    int task_prio, task_stack, buffer_size;
    const char *user_agent;
    int pingpong_timeout_sec;
    bool disable_pingpong_discon;
    int reconnect_timeout_ms, network_timeout_ms;
    size_t ping_interval_sec;
};

esp_websocket_client_handle_t esp_websocket_client_init(const esp_websocket_client_config_t *config);
esp_err_t esp_websocket_register_events(esp_websocket_client_handle_t client, int event, esp_event_handler_t handler, void *arg);
esp_err_t esp_websocket_client_start(esp_websocket_client_handle_t client);
esp_err_t esp_websocket_client_stop(esp_websocket_client_handle_t client);
esp_err_t esp_websocket_client_destroy(esp_websocket_client_handle_t client);
int esp_websocket_client_send_text(esp_websocket_client_handle_t client, const char *data, int len, uint32_t timeout);

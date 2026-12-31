# OpenRRC client of the ESP32-P4 display. For other chips this component is empty.
if(NOT IDF_TARGET STREQUAL "esp32p4")
    idf_component_register()
    return()
endif()

# CONFIG_ options choose source files only. The requirements must not depend on them.
set(SRCS)
if(CONFIG_RRC_CLIENT)
    list(APPEND SRCS "rrc_client.cpp" "engine.cpp" "keyer_runner.cpp" "audio_loop.cpp" "key_inputs.cpp" "keyer.cpp" "start_check.cpp"
         "sidetone.cpp"
         "level_meter.cpp" "contact_input.cpp" "session.cpp" "call.cpp" "radio_link.cpp" "voice.cpp" "listen_filter.cpp" "rate_converter.cpp" "dot_product_p4.S" "stream_meter.cpp" "mute_memory.cpp" "cat_guard.cpp"
         "connection.cpp" "network_port.cpp" "resolver.cpp" "wifi_watch.cpp" "cat_port.cpp" "cat_probe.cpp"
         "status_relay.cpp" "loss_window.cpp" "settings_store.cpp" "settings_book.cpp" "settings_model.cpp" "settings_codec.cpp")
    if(CONFIG_RRC_KEYING_TEST)
        list(APPEND SRCS "keying_probe.cpp" "delay_meter.cpp")
    else()
        list(APPEND SRCS "keying_probe_off.cpp")
    endif()
    if(CONFIG_RRC_KEYING_SELF_TEST)
        list(APPEND SRCS "keying_self_test.cpp")
    else()
        list(APPEND SRCS "keying_self_test_off.cpp")
    endif()
    if(CONFIG_RRC_CALL_TEST)
        list(APPEND SRCS "call_test.cpp")
    else()
        list(APPEND SRCS "call_test_off.cpp")
    endif()
    if(CONFIG_RRC_TRANSMIT_TEST)
        list(APPEND SRCS "transmit_test.cpp")
    else()
        list(APPEND SRCS "transmit_test_off.cpp")
    endif()
    if(CONFIG_RRC_CW_TEST)
        list(APPEND SRCS "cw_test.cpp" "cw_sequence.cpp")
    else()
        list(APPEND SRCS "cw_test_off.cpp")
    endif()
    if(CONFIG_RRC_USB_AUDIO)
        list(APPEND SRCS "usb_sound.cpp")
    else()
        list(APPEND SRCS "usb_sound_off.cpp")
    endif()
    if(CONFIG_RRC_LOAD_TEST)
        list(APPEND SRCS "load_test.cpp")
    else()
        list(APPEND SRCS "load_test_off.cpp")
    endif()
    if(CONFIG_RRC_DOT_CHECK)
        list(APPEND SRCS "dot_check.cpp")
    else()
        list(APPEND SRCS "dot_check_off.cpp")
    endif()
endif()

idf_component_register(SRCS ${SRCS}
                       INCLUDE_DIRS "include"
                       REQUIRES esp_driver_i2c esp_event
                       PRIV_REQUIRES board_audio usb_audio openrrc_core esp_driver_gpio esp_driver_uart esp_netif esp_ringbuf
                                     esp_rom esp_timer esp_wifi heap lwip nvs_flash)

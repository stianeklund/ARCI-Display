# USB sound card (speaker and microphone) on the ESP32-P4's own USB. For other chips this component is empty.
if(NOT IDF_TARGET STREQUAL "esp32p4")
    idf_component_register()
    return()
endif()

idf_component_register(SRCS "usb_audio.cpp" "usb_audio_descriptors.cpp"
                       INCLUDE_DIRS "include"
                       REQUIRES board_audio
                       PRIV_REQUIRES espressif__esp_tinyusb)

# Sizes of the queues between USB and the audio task, the one place for them: 96 bytes are 1 ms (48 kHz, 16 bit, mono)
math(EXPR target_bytes "6 * 96")
math(EXPR fifo_bytes "12 * 96")
set(packet_bytes 98)  # 1 ms and one sample more

# TinyUSB's tusb_config.h in esp_tinyusb knows nothing of audio, so its audio driver is set up here. PUBLIC, because
# the driver and its users must see the same values.
idf_component_get_property(tinyusb_lib espressif__esp_tinyusb COMPONENT_LIB)
target_compile_definitions(${tinyusb_lib} PUBLIC
    CFG_TUD_AUDIO=1
    CFG_TUD_AUDIO_ENABLE_EP_IN=1
    CFG_TUD_AUDIO_ENABLE_EP_OUT=1
    CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP=1
    CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX=${packet_bytes}
    CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX=${packet_bytes}
    CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ=${fifo_bytes}
    CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ=${fifo_bytes}
    USB_AUDIO_TARGET_BYTES=${target_bytes})

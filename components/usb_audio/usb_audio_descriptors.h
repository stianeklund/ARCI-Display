#pragma once

#include <cstdint>

#include "tusb.h"

namespace usb_audio {

constexpr uint8_t kClockId = 0x10;
constexpr uint8_t kOutInterface = 1;  // Streaming, PC to device
constexpr uint8_t kInInterface = 2;   // Streaming, device to PC

extern const tusb_desc_device_t kDeviceDescriptor;
extern const tusb_desc_device_qualifier_t kQualifierDescriptor;
extern const uint8_t *const kConfigurationDescriptor;
extern const char *kStrings[];
extern const int kStringCount;

}  // namespace usb_audio

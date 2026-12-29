#include "usb_audio_descriptors.h"

#include <array>

#include "board_audio_format.h"

// UAC2: one function with one fixed clock, a speaker and a microphone. No feature unit (Windows then does the volume
// in software) and no interrupt endpoint.
namespace usb_audio {
namespace {

// For testing only
constexpr uint16_t kVendorId = 0x303A;
constexpr uint16_t kProductId = 0x4020;

constexpr uint8_t kStringManufacturer = 1;
constexpr uint8_t kStringProduct = 2;
constexpr uint8_t kStringSerial = 3;

constexpr uint8_t kSpeakerStream = 0x01;  // Terminal IDs
constexpr uint8_t kSpeaker = 0x02;
constexpr uint8_t kMicrophone = 0x03;
constexpr uint8_t kMicrophoneStream = 0x04;

constexpr uint8_t kOutEndpoint = 0x01;
constexpr uint8_t kFeedbackEndpoint = 0x81;
constexpr uint8_t kInEndpoint = 0x82;

constexpr uint8_t kIntervalMs = 1;  // As full speed counts
constexpr uint8_t kSampleBytes = 2;
// 1 ms of sound and one sample more
constexpr uint16_t kPacketBytes = (board_audio::kSampleRateHz / 1000 + 1) * kSampleBytes;
static_assert(kPacketBytes == CFG_TUD_AUDIO_FUNC_1_EP_IN_SZ_MAX);
static_assert(kPacketBytes == CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX);

constexpr uint8_t kAsynchronousData = static_cast<uint8_t>(TUSB_XFER_ISOCHRONOUS) |
                                      static_cast<uint8_t>(TUSB_ISO_EP_ATT_ASYNCHRONOUS) |
                                      static_cast<uint8_t>(TUSB_ISO_EP_ATT_DATA);

constexpr uint16_t kControlEntities = TUD_AUDIO20_DESC_CLK_SRC_LEN + 2 * TUD_AUDIO20_DESC_INPUT_TERM_LEN +
                                      2 * TUD_AUDIO20_DESC_OUTPUT_TERM_LEN;
constexpr uint16_t kStreamLength = 2 * TUD_AUDIO20_DESC_STD_AS_LEN + TUD_AUDIO20_DESC_CS_AS_INT_LEN +
                                   TUD_AUDIO20_DESC_TYPE_I_FORMAT_LEN + TUD_AUDIO20_DESC_STD_AS_ISO_EP_LEN +
                                   TUD_AUDIO20_DESC_CS_AS_ISO_EP_LEN;
constexpr uint16_t kTotalLength = TUD_CONFIG_DESC_LEN + TUD_AUDIO20_DESC_IAD_LEN + TUD_AUDIO20_DESC_STD_AC_LEN +
                                  TUD_AUDIO20_DESC_CS_AC_LEN + kControlEntities + kStreamLength +
                                  TUD_AUDIO20_DESC_STD_AS_ISO_FB_EP_LEN + kStreamLength;

#define ALTERNATE_AND_FORMAT(interface, endpoints, terminal)                                                      \
    TUD_AUDIO20_DESC_STD_AS_INT(interface, 0, 0, 0), TUD_AUDIO20_DESC_STD_AS_INT(interface, 1, endpoints, 0),     \
        TUD_AUDIO20_DESC_CS_AS_INT(terminal, AUDIO20_CTRL_NONE, AUDIO20_FORMAT_TYPE_I,                            \
                                   AUDIO20_DATA_FORMAT_TYPE_I_PCM, 1, AUDIO20_CHANNEL_CONFIG_NON_PREDEFINED, 0),  \
        TUD_AUDIO20_DESC_TYPE_I_FORMAT(kSampleBytes, 8 * kSampleBytes)

#define DATA_ENDPOINT(address)                                                                                    \
    TUD_AUDIO20_DESC_STD_AS_ISO_EP(address, kAsynchronousData, kPacketBytes, kIntervalMs),                        \
        TUD_AUDIO20_DESC_CS_AS_ISO_EP(AUDIO20_CS_AS_ISO_DATA_EP_ATT_NON_MAX_PACKETS_OK, AUDIO20_CTRL_NONE,        \
                                      AUDIO20_CS_AS_ISO_DATA_EP_LOCK_DELAY_UNIT_UNDEFINED, 0)

#define CONFIGURATION                                                                                             \
    TUD_CONFIG_DESCRIPTOR(1, 3, 0, kTotalLength, 0, 100), TUD_AUDIO20_DESC_IAD(0, 3, 0),                          \
        TUD_AUDIO20_DESC_STD_AC(0, 0, kStringProduct),                                                            \
        TUD_AUDIO20_DESC_CS_AC(0x0200, AUDIO20_FUNC_IO_BOX, kControlEntities, 0),                                 \
        TUD_AUDIO20_DESC_CLK_SRC(kClockId, AUDIO20_CLOCK_SOURCE_ATT_INT_FIX_CLK,                                  \
                                 (AUDIO20_CTRL_R << AUDIO20_CLOCK_SOURCE_CTRL_CLK_FRQ_POS) |                      \
                                     (AUDIO20_CTRL_R << AUDIO20_CLOCK_SOURCE_CTRL_CLK_VAL_POS),                   \
                                 0, 0),                                                                           \
        TUD_AUDIO20_DESC_INPUT_TERM(kSpeakerStream, AUDIO_TERM_TYPE_USB_STREAMING, 0, kClockId, 1,                \
                                    AUDIO20_CHANNEL_CONFIG_NON_PREDEFINED, 0, 0, 0),                              \
        TUD_AUDIO20_DESC_OUTPUT_TERM(kSpeaker, AUDIO_TERM_TYPE_OUT_GENERIC_SPEAKER, 0, kSpeakerStream, kClockId,  \
                                     0, 0),                                                                       \
        TUD_AUDIO20_DESC_INPUT_TERM(kMicrophone, AUDIO_TERM_TYPE_IN_GENERIC_MIC, 0, kClockId, 1,                  \
                                    AUDIO20_CHANNEL_CONFIG_NON_PREDEFINED, 0, 0, 0),                              \
        TUD_AUDIO20_DESC_OUTPUT_TERM(kMicrophoneStream, AUDIO_TERM_TYPE_USB_STREAMING, 0, kMicrophone, kClockId,  \
                                     0, 0),                                                                       \
        ALTERNATE_AND_FORMAT(kOutInterface, 2, kSpeakerStream),                                                   \
        DATA_ENDPOINT(kOutEndpoint),                                                                              \
        TUD_AUDIO20_DESC_STD_AS_ISO_FB_EP(kFeedbackEndpoint, 4, kIntervalMs),                                     \
        ALTERNATE_AND_FORMAT(kInInterface, 1, kMicrophoneStream), DATA_ENDPOINT(kInEndpoint)

constexpr uint8_t kConfiguration[] = {CONFIGURATION};

#undef CONFIGURATION
#undef DATA_ENDPOINT
#undef ALTERNATE_AND_FORMAT

// The bLength of the descriptors must lead exactly to the end, and wTotalLength must say the same
template <size_t N>
constexpr bool lengths_agree(const uint8_t (&bytes)[N]) {
    size_t at = 0;
    size_t control = 0;  // Where the class-specific AC header starts
    while (at < N && bytes[at] != 0) {
        if (at == TUD_CONFIG_DESC_LEN + TUD_AUDIO20_DESC_IAD_LEN + TUD_AUDIO20_DESC_STD_AC_LEN) {
            control = at;
        }
        at += bytes[at];
    }
    const size_t control_total = bytes[control + 6] | (bytes[control + 7] << 8);
    size_t entities = control;
    while (entities < control + control_total && bytes[entities] != 0) {
        entities += bytes[entities];
    }
    return at == N && (bytes[2] | (bytes[3] << 8)) == N && control != 0 && entities == control + control_total &&
           bytes[entities + 1] == TUSB_DESC_INTERFACE;
}
static_assert(sizeof(kConfiguration) == kTotalLength && lengths_agree(kConfiguration));

}  // namespace

const tusb_desc_device_t kDeviceDescriptor = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,  // With an interface association
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = kVendorId,
    .idProduct = kProductId,
    .bcdDevice = 0x0102,
    .iManufacturer = kStringManufacturer,
    .iProduct = kStringProduct,
    .iSerialNumber = kStringSerial,
    .bNumConfigurations = 1,
};

const tusb_desc_device_qualifier_t kQualifierDescriptor = {
    .bLength = sizeof(tusb_desc_device_qualifier_t),
    .bDescriptorType = TUSB_DESC_DEVICE_QUALIFIER,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 1,
    .bReserved = 0,
};

const uint8_t *const kConfigurationDescriptor = kConfiguration;

namespace {
constexpr char kEnglish[] = {0x09, 0x04, 0};
}
const char *kStrings[] = {kEnglish, "ARCI", "ARCI Radio", "1"};
const int kStringCount = sizeof(kStrings) / sizeof(kStrings[0]);

}  // namespace usb_audio

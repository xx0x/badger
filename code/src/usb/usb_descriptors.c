/*
MIT License

Copyright (c) 2026 Vaclav Mach

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

/**
 * @file usb_descriptors.c
 * @brief USB descriptors for the Badger's USB MIDI and USB audio interfaces, or the test mode's serial port.
 */

#include "usb_descriptors.h"

#include "py32f0xx.h"
#include "tusb.h"

#include <string.h>

#define USB_VID 0xCafe
#define USB_PID 0x4014
/* The test mode is a different device (a serial port, no MIDI), so it gets its own PID:
 * hosts cache what they learned about a VID/PID pair and would get confused otherwise. */
#define USB_PID_TEST_MODE 0x4015

static bool test_mode = false;

void usb_descriptors_select_test_mode(void)
{
    test_mode = true;
}

enum
{
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
    STRID_TEST_MODE,
    STRID_AUDIO,
};

static tusb_desc_device_t const desc_device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = 0x00,
    .bDeviceSubClass = 0x00,
    .bDeviceProtocol = 0x00,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor = USB_VID,
    .idProduct = USB_PID,
    /* 0x0200 since USB audio joined MIDI: a new revision makes Windows install the device afresh,
     * rather than applying what it remembers about the MIDI only one. */
    .bcdDevice = 0x0200,

    .iManufacturer = STRID_MANUFACTURER,
    .iProduct = STRID_PRODUCT,
    .iSerialNumber = STRID_SERIAL,

    .bNumConfigurations = 0x01};

/* TinyUSB's CDC descriptor carries an IAD, so the device has to announce it uses them. */
static tusb_desc_device_t const desc_device_test_mode = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC,
    .bDeviceSubClass = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor = USB_VID,
    .idProduct = USB_PID_TEST_MODE,
    .bcdDevice = 0x0100,

    .iManufacturer = STRID_MANUFACTURER,
    .iProduct = STRID_TEST_MODE,
    .iSerialNumber = STRID_SERIAL,

    .bNumConfigurations = 0x01};

uint8_t const *tud_descriptor_device_cb(void)
{
    return (uint8_t const *)(test_mode ? &desc_device_test_mode : &desc_device);
}

/* No IADs: hosts group the audio interfaces (MIDI is one too) by the audio class rules. */
enum
{
    ITF_NUM_MIDI = 0,
    ITF_NUM_MIDI_STREAMING,
    ITF_NUM_AUDIO_CONTROL,
    ITF_NUM_AUDIO_STREAMING,
    ITF_NUM_TOTAL
};

/* The PY32 shares the FIFO between IN and OUT of the same endpoint number, so IN and OUT
 * must use different endpoint numbers (CFG_TUD_ENDPOINT_ONE_DIRECTION_ONLY, see tusb_mcu.h).
 * The FIFOs are fixed in size: EP1 has 64 bytes, EP2-4 128 and EP5 512 (measured, the MAXP register
 * saturates there), so the audio packets (up to 196 bytes) can only go to EP5. */
#define EPNUM_MIDI_OUT 0x01
#define EPNUM_MIDI_IN 0x02
#define EPNUM_AUDIO_IN 0x05

/* Recording: the Badger's output is an external line input, streamed to the computer. */
#define UAC1_ENTITY_INPUT_TERMINAL 0x01
#define UAC1_ENTITY_OUTPUT_TERMINAL 0x02

#define UAC1_CHANNELS_STEREO (AUDIO10_CHANNEL_CONFIG_LEFT_FRONT | AUDIO10_CHANNEL_CONFIG_RIGHT_FRONT)

#define UAC1_AC_TERMINALS_LEN (TUD_AUDIO10_DESC_INPUT_TERM_LEN + TUD_AUDIO10_DESC_OUTPUT_TERM_LEN)

#define UAC1_DESC_LEN                                                                                          \
    (TUD_AUDIO10_DESC_STD_AC_LEN + TUD_AUDIO10_DESC_CS_AC_LEN(1) + UAC1_AC_TERMINALS_LEN +                     \
     /* Alternate 0 (no bandwidth), then alternate 1 with the data endpoint */                                 \
     TUD_AUDIO10_DESC_STD_AS_LEN + TUD_AUDIO10_DESC_STD_AS_LEN + TUD_AUDIO10_DESC_CS_AS_INT_LEN +              \
     TUD_AUDIO10_DESC_TYPE_I_FORMAT_LEN(1) + TUD_AUDIO10_DESC_STD_AS_ISO_EP_LEN + TUD_AUDIO10_DESC_CS_AS_ISO_EP_LEN)

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN + UAC1_DESC_LEN)

static uint8_t const desc_fs_configuration[] = {
    /* Config number, interface count, string index, total length, attribute, power in mA */
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

    /* Interface number, string index, EP Out & EP In address, EP size */
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 0, EPNUM_MIDI_OUT, (0x80 | EPNUM_MIDI_IN), 64),

    /* ----- USB audio: the Badger's output as a stereo input of the computer ----- */
    TUD_AUDIO10_DESC_STD_AC(ITF_NUM_AUDIO_CONTROL, 0x00, STRID_AUDIO),
    TUD_AUDIO10_DESC_CS_AC(0x0100, UAC1_AC_TERMINALS_LEN, ITF_NUM_AUDIO_STREAMING),
    TUD_AUDIO10_DESC_INPUT_TERM(UAC1_ENTITY_INPUT_TERMINAL, AUDIO_TERM_TYPE_EXTERNAL_LINE_CONNECTOR, 0x00,
                                BADGER_USB_AUDIO_CHANNELS, UAC1_CHANNELS_STEREO, 0x00, 0x00),
    TUD_AUDIO10_DESC_OUTPUT_TERM(UAC1_ENTITY_OUTPUT_TERMINAL, AUDIO_TERM_TYPE_USB_STREAMING, 0x00,
                                 UAC1_ENTITY_INPUT_TERMINAL, 0x00),

    TUD_AUDIO10_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING, 0x00, 0x00, 0x00),
    TUD_AUDIO10_DESC_STD_AS_INT(ITF_NUM_AUDIO_STREAMING, 0x01, 0x01, 0x00),
    TUD_AUDIO10_DESC_CS_AS_INT(UAC1_ENTITY_OUTPUT_TERMINAL, 0x01, AUDIO10_DATA_FORMAT_TYPE_I_PCM),
    TUD_AUDIO10_DESC_TYPE_I_FORMAT(BADGER_USB_AUDIO_CHANNELS, BADGER_USB_AUDIO_BYTES_PER_SAMPLE,
                                   BADGER_USB_AUDIO_RESOLUTION, BADGER_USB_AUDIO_SAMPLE_RATE),
    /* Asynchronous: the Badger's crystal sets the rate, the flow control adds or drops a frame per packet */
    TUD_AUDIO10_DESC_STD_AS_ISO_EP((0x80 | EPNUM_AUDIO_IN),
                                   (uint8_t)(TUSB_XFER_ISOCHRONOUS | TUSB_ISO_EP_ATT_ASYNCHRONOUS),
                                   BADGER_USB_AUDIO_EP_SIZE, 0x01, 0x00),
    TUD_AUDIO10_DESC_CS_AS_ISO_EP(AUDIO10_CS_AS_ISO_DATA_EP_ATT_SAMPLING_FRQ,
                                  AUDIO10_CS_AS_ISO_DATA_EP_LOCK_DELAY_UNIT_UNDEFINED, 0x0000)};

TU_VERIFY_STATIC(sizeof(desc_fs_configuration) == CONFIG_TOTAL_LEN, "Configuration length is off");

enum
{
    ITF_NUM_TEST_CDC = 0,
    ITF_NUM_TEST_CDC_DATA,
    ITF_NUM_TEST_TOTAL
};

#define CONFIG_TEST_MODE_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

/* Only one of the two configurations is ever in use, so the endpoint numbers may overlap the MIDI ones.
 * Same rule as above though: IN and OUT on different endpoint numbers (6 endpoints in total, EP0 included). */
#define EPNUM_TEST_CDC_OUT 0x01
#define EPNUM_TEST_CDC_IN 0x02
#define EPNUM_TEST_CDC_NOTIFY 0x03

static uint8_t const desc_fs_configuration_test_mode[] = {
    /* Config number, interface count, string index, total length, attribute, power in mA */
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TEST_TOTAL, 0, CONFIG_TEST_MODE_TOTAL_LEN, 0x00, 100),

    /* Interface number, string index, EP notification address and size, EP data address (out, in) and size */
    TUD_CDC_DESCRIPTOR(ITF_NUM_TEST_CDC, STRID_TEST_MODE, (0x80 | EPNUM_TEST_CDC_NOTIFY), 8, EPNUM_TEST_CDC_OUT,
                       (0x80 | EPNUM_TEST_CDC_IN), 64)};

TU_VERIFY_STATIC(sizeof(desc_fs_configuration_test_mode) == CONFIG_TEST_MODE_TOTAL_LEN,
                 "Test mode configuration length is off");

uint8_t const *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index; /* for multiple configurations */
    return test_mode ? desc_fs_configuration_test_mode : desc_fs_configuration;
}

static char const *string_desc_arr[] = {
    (const char[]){0x09, 0x04}, /* 0: supported language is English (0x0409) */
    "xx0x",                     /* 1: Manufacturer */
    "The Badger",               /* 2: Product */
    NULL,                       /* 3: Serial, built from the MCU unique ID */
    "The Badger Test Mode",     /* 4: Product in the test mode, also the CDC interface name */
    "The Badger Audio",         /* 5: USB audio interface */
};

static uint16_t desc_str[32 + 1];

/**
 * @brief Renders the 96-bit MCU unique ID as a 24-character hex serial number.
 */
static size_t usb_serial_from_uid(uint16_t *utf16, size_t max_chars)
{
    static char const kHexDigits[] = "0123456789ABCDEF";
    volatile uint32_t const *uid = (volatile uint32_t const *)UID_BASE;

    size_t count = 0;
    for (size_t word = 0; word < 3U; ++word)
    {
        const uint32_t value = uid[word];
        for (size_t nibble = 0; nibble < 8U; ++nibble)
        {
            if (count >= max_chars)
            {
                return count;
            }
            const uint32_t shift = 28U - (nibble * 4U);
            utf16[count] = (uint16_t)kHexDigits[(value >> shift) & 0x0FU];
            ++count;
        }
    }

    return count;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    size_t chr_count;
    const size_t max_count = (sizeof(desc_str) / sizeof(desc_str[0])) - 1U; /* -1 for the header */

    switch (index)
    {
    case STRID_LANGID:
        memcpy(&desc_str[1], string_desc_arr[0], 2);
        chr_count = 1;
        break;

    case STRID_SERIAL:
        chr_count = usb_serial_from_uid(desc_str + 1, max_count);
        break;

    default:
        if (index >= (sizeof(string_desc_arr) / sizeof(string_desc_arr[0])))
        {
            return NULL;
        }

        {
            char const *str = string_desc_arr[index];

            chr_count = strlen(str);
            if (chr_count > max_count)
            {
                chr_count = max_count;
            }

            /* Convert ASCII string into UTF-16 */
            for (size_t i = 0; i < chr_count; ++i)
            {
                desc_str[1 + i] = (uint16_t)str[i];
            }
        }
        break;
    }

    /* First byte is length (including header), second byte is string type */
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2U * chr_count + 2U));

    return desc_str;
}

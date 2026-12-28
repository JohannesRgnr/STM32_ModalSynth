/**
 * @file usb_descriptors.c
 * @brief USB descriptors of the Modal Synth: one MIDI interface (1 MIDI in + 1 MIDI out port)
 * @note  Adapted from TinyUSB's midi_test example (MIT licence). The host reads these during enumeration
 *        to learn what the device is: vendor/product IDs, names, interfaces and endpoints.
 */
#include <string.h>
#include "tusb.h"
#include "stm32f7xx.h"

/* USB IDs: 0x1209 / 0x0001 is the pid.codes "test PID", free for private development, not for products */
#define USB_VID     0x1209
#define USB_PID     0x0001

/*------------------------- Device descriptor -------------------------*/
static const tusb_desc_device_t desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,               // USB 2.0
    .bDeviceClass       = 0x00,                 // class defined per interface (MIDI = audio class)
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,               // device version 1.00
    .iManufacturer      = 1,                    // string indices, see string_desc_arr
    .iProduct           = 2,
    .iSerialNumber      = 3,
    .bNumConfigurations = 1
};

const uint8_t *tud_descriptor_device_cb(void)
{
    return (const uint8_t *)&desc_device;
}

/*------------------------- Configuration descriptor -------------------------*/
enum { ITF_NUM_MIDI = 0, ITF_NUM_MIDI_STREAMING, ITF_NUM_TOTAL };

#define CONFIG_TOTAL_LEN    (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN)
#define EPNUM_MIDI_OUT      0x01                // host -> synth (notes in)
#define EPNUM_MIDI_IN       0x81                // synth -> host (unused for now)

// Full speed: 64-byte packets (used if the host port is only full speed)
static const uint8_t desc_fs_configuration[] =
{
    // config number, interface count, string index, total length, attributes, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    // interface number, string index, EP out, EP in, EP size
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 0, EPNUM_MIDI_OUT, EPNUM_MIDI_IN, 64)
};

// High speed: 512-byte bulk packets
static const uint8_t desc_hs_configuration[] =
{
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    TUD_MIDI_DESCRIPTOR(ITF_NUM_MIDI, 0, EPNUM_MIDI_OUT, EPNUM_MIDI_IN, 512)
};

const uint8_t *tud_descriptor_configuration_cb(uint8_t index)
{
    (void)index;
    return (tud_speed_get() == TUSB_SPEED_HIGH) ? desc_hs_configuration : desc_fs_configuration;
}

/*------------------------- High-speed extras -------------------------*/
// A high-speed device must describe how it would look at the other speed (device qualifier
// and "other speed" configuration); hosts ask for these during enumeration.
static const tusb_desc_device_qualifier_t desc_device_qualifier =
{
    .bLength            = sizeof(tusb_desc_device_qualifier_t),
    .bDescriptorType    = TUSB_DESC_DEVICE_QUALIFIER,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .bNumConfigurations = 1,
    .bReserved          = 0x00
};

const uint8_t *tud_descriptor_device_qualifier_cb(void)
{
    return (const uint8_t *)&desc_device_qualifier;
}

static uint8_t desc_other_speed_config[CONFIG_TOTAL_LEN];

const uint8_t *tud_descriptor_other_speed_configuration_cb(uint8_t index)
{
    (void)index;
    // the configuration of the speed we are NOT running at, with the descriptor type changed
    memcpy(desc_other_speed_config,
           (tud_speed_get() == TUSB_SPEED_HIGH) ? desc_fs_configuration : desc_hs_configuration,
           CONFIG_TOTAL_LEN);
    desc_other_speed_config[1] = TUSB_DESC_OTHER_SPEED_CONFIG;
    return desc_other_speed_config;
}

/*------------------------- Strings -------------------------*/
enum { STRID_LANGID = 0, STRID_MANUFACTURER, STRID_PRODUCT, STRID_SERIAL };

static const char *string_desc_arr[] =
{
    (const char[]){ 0x09, 0x04 },   // 0: language English (0x0409)
    "Johannes Regnier",             // 1: manufacturer
    "Modal Synth",                  // 2: product: the name shown in the MIDI device lists
    NULL,                           // 3: serial number, made from the chip's unique ID
};

static uint16_t desc_str[32 + 1];   // UTF-16 string buffer, [0] = length and type

/** Serial number: the 96-bit unique ID of the STM32 as 24 hex digits */
static size_t serial_from_uid(uint16_t *out)
{
    static const char hex[] = "0123456789ABCDEF";
    const uint8_t *uid = (const uint8_t *)UID_BASE;
    for (int i = 0; i < 12; i++)
    {
        out[2 * i]     = hex[uid[i] >> 4];
        out[2 * i + 1] = hex[uid[i] & 0x0F];
    }
    return 24;
}

const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    size_t count;

    if (index == STRID_LANGID)
    {
        memcpy(&desc_str[1], string_desc_arr[0], 2);
        count = 1;
    }
    else if (index == STRID_SERIAL)
    {
        count = serial_from_uid(&desc_str[1]);
    }
    else
    {
        if (index >= sizeof(string_desc_arr) / sizeof(string_desc_arr[0]))
            return NULL;
        const char *str = string_desc_arr[index];
        count = strlen(str);
        if (count > 32)
            count = 32;
        for (size_t i = 0; i < count; i++)
            desc_str[1 + i] = (uint16_t)str[i];     // ASCII to UTF-16
    }

    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * count + 2));   // length in bytes, then type
    return desc_str;
}

// src/usb_descriptors.c : the board's "ID card" (device, configuration and string descriptors).
// USB_STAGE 1 describes a CDC serial port, USB_STAGE 2 describes a USBTMC instrument.
// The two stages use different product IDs so Windows never reuses a stale driver from the other one.

#include <string.h>
#include "pico/unique_id.h"
#include "tusb.h"
#include "usb_stage.h"

#if USB_STAGE == 2
#include "class/usbtmc/usbtmc.h"
#include "class/usbtmc/usbtmc_device.h"
#ifndef TUD_USBTMC_PROTOCOL_STD
#define TUD_USBTMC_PROTOCOL_STD 0x00u        // protocol 0 = plain USBTMC (1 would be USB488)
#endif
#endif

#define USB_VID   0xCAFE                      // TinyUSB's test vendor ID: fine for a class project
#if USB_STAGE == 1
#define USB_PID   0x4010
#else
#define USB_PID   0x4011
#endif
#define USB_BCD   0x0200

//--------------------------------------------------------------------+
// Device descriptor
//--------------------------------------------------------------------+
static tusb_desc_device_t const desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = USB_BCD,
#if USB_STAGE == 1
    .bDeviceClass       = TUSB_CLASS_MISC,         // CDC uses an interface association descriptor
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,
#else
    .bDeviceClass       = TUSB_CLASS_UNSPECIFIED,  // USBTMC declares its class on the interface
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
#endif
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01
};

uint8_t const *tud_descriptor_device_cb(void) {
    return (uint8_t const *)&desc_device;
}

//--------------------------------------------------------------------+
// Configuration descriptor
//--------------------------------------------------------------------+
#if USB_STAGE == 1

enum { ITF_NUM_CDC = 0, ITF_NUM_CDC_DATA, ITF_NUM_TOTAL };
#define EPNUM_CDC_NOTIF   0x81
#define EPNUM_CDC_OUT     0x02
#define EPNUM_CDC_IN      0x82
#define CONFIG_TOTAL_LEN  (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

static uint8_t const desc_fs_configuration[] = {
    // config number, interface count, string index, total length, attributes, power (mA)
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    // interface number, string index, notification ep, notification size, out ep, in ep, packet size
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 4, EPNUM_CDC_NOTIF, 8, EPNUM_CDC_OUT, EPNUM_CDC_IN, 64),
};

#else

enum { ITF_NUM_USBTMC = 0, ITF_NUM_TOTAL };
#define EPNUM_TMC_OUT     0x01
#define EPNUM_TMC_IN      0x81
#define CONFIG_TOTAL_LEN  (TUD_CONFIG_DESC_LEN + TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN)

static uint8_t const desc_fs_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),
    // interface number, number of endpoints, string index, protocol (plain USBTMC)
    TUD_USBTMC_IF_DESCRIPTOR(ITF_NUM_USBTMC, 2u, 4u, TUD_USBTMC_PROTOCOL_STD),
    // bulk OUT, bulk IN, bulk packet size
    TUD_USBTMC_BULK_DESCRIPTORS(EPNUM_TMC_OUT, EPNUM_TMC_IN, 64),
};

#endif

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return desc_fs_configuration;
}

//--------------------------------------------------------------------+
// String descriptors
//--------------------------------------------------------------------+
enum { STRID_LANGID = 0, STRID_MANUFACTURER, STRID_PRODUCT, STRID_SERIAL, STRID_INTERFACE };

static char const *const string_desc_arr[] = {
    (const char[]){ 0x09, 0x04 },     // 0: language = English (0x0409)
    "ECE 36200",                      // 1: manufacturer
#if USB_STAGE == 1
    "Proton USB test (CDC)",          // 2: product
#else
    "Proton Scope / Logic Analyzer",  // 2: product
#endif
    NULL,                             // 3: serial number = board unique ID
#if USB_STAGE == 1
    "CDC",                            // 4: interface
#else
    "USBTMC",
#endif
};

static uint16_t desc_str[32 + 1];

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    size_t chr_count;
    char serial_str[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    const char *str = NULL;

    if (index == STRID_LANGID) {
        memcpy(&desc_str[1], string_desc_arr[0], 2);
        chr_count = 1;
    } else {
        if (index == STRID_SERIAL) {
            pico_get_unique_board_id_string(serial_str, sizeof serial_str);
            str = serial_str;
        } else if (index < sizeof string_desc_arr / sizeof string_desc_arr[0]) {
            str = string_desc_arr[index];
        }
        if (str == NULL) return NULL;

        chr_count = strlen(str);
        size_t const max_count = sizeof desc_str / sizeof desc_str[0] - 1;   // leave room for the header
        if (chr_count > max_count) chr_count = max_count;
        for (size_t i = 0; i < chr_count; i++) desc_str[1 + i] = (uint16_t)str[i];   // ASCII -> UTF-16
    }

    // first 16-bit word: length in bytes (including this header) and descriptor type
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return desc_str;
}
/*
 * usb_descriptors.c -- USBTMC (USB488) device, RP2350 full-speed.
 * Derived from the TinyUSB usbtmc example (MIT license), with the BSP
 * dependency (bsp/board_api.h) and the high-speed code removed.
 */

#include <string.h>
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "tusb.h"
#include "class/usbtmc/usbtmc.h"
#include "class/usbtmc/usbtmc_device.h"

// Test VID/PID. If Windows previously cached a broken driver for a VID/PID,
// change the PID (or uninstall the device in Device Manager) and replug.
#define USB_VID   0xCAFE
#define USB_PID   0x4012  
#define USB_BCD   0x0200

//--------------------------------------------------------------------+
// Device Descriptor
//--------------------------------------------------------------------+
tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = USB_BCD,

    // USBTMC puts its class codes in the INTERFACE descriptor, not here.
    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,

    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = 0x0100,

    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,

    .bNumConfigurations = 0x01
};

uint8_t const * tud_descriptor_device_cb(void)
{
  return (uint8_t const *) &desc_device;
}

//--------------------------------------------------------------------+
// Configuration Descriptor
//--------------------------------------------------------------------+
#define TUD_USBTMC_DESC_MAIN(_itfnum, _bNumEndpoints, _bulkMaxPacketLength) \
  TUD_USBTMC_IF_DESCRIPTOR(_itfnum, _bNumEndpoints, /*_stridx=*/ 4u, TUD_USBTMC_PROTOCOL_STD), \
  TUD_USBTMC_BULK_DESCRIPTORS(/*OUT=*/ 0x01, /*IN=*/ 0x81, _bulkMaxPacketLength)

#if CFG_TUD_USBTMC_ENABLE_INT_EP
  #define TUD_USBTMC_DESC(_itfnum, _bulkMaxPacketLength) \
    TUD_USBTMC_DESC_MAIN(_itfnum, /*_epCount=*/ 3, _bulkMaxPacketLength), \
    TUD_USBTMC_INT_DESCRIPTOR(/*INT ep#=*/ 0x82, /*epMaxSize=*/ 8, /*bInterval=*/ 16u)
  #define TUD_USBTMC_DESC_LEN \
    (TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN + TUD_USBTMC_INT_DESCRIPTOR_LEN)
#else
  #define TUD_USBTMC_DESC(_itfnum, _bulkMaxPacketLength) \
    TUD_USBTMC_DESC_MAIN(_itfnum, /*_epCount=*/ 2, _bulkMaxPacketLength)
  #define TUD_USBTMC_DESC_LEN \
    (TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN)
#endif

enum
{
  ITF_NUM_USBTMC,
  ITF_NUM_TOTAL
};

#define CONFIG_TOTAL_LEN    (TUD_CONFIG_DESC_LEN + TUD_USBTMC_DESC_LEN)

uint8_t const desc_fs_configuration[] =
{
  // Config number, interface count, string index, total length, attribute, power (mA)
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

  // RP2350 USB is full-speed: 64-byte bulk packets
  TUD_USBTMC_DESC(ITF_NUM_USBTMC, 64),
};

uint8_t const * tud_descriptor_configuration_cb(uint8_t index)
{
  (void) index;
  return desc_fs_configuration;
}

//--------------------------------------------------------------------+
// String Descriptors
//--------------------------------------------------------------------+
enum {
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
  STRID_USBTMC,
};

static char const *string_desc_arr[] =
{
  (const char[]) { 0x09, 0x04 },   // 0: English (0x0409)
  "ECE362",                        // 1: Manufacturer
  "ProtonScope",                   // 2: Product
  NULL,                            // 3: Serial (generated from flash unique ID)
  "ProtonScope USBTMC",            // 4: USBTMC interface
};

static uint16_t _desc_str[32 + 1];

// Fill UTF-16 serial number from the RP2350's unique board ID.
// VISA uses this in the resource name: USB0::0xCAFE::0x4010::<serial>::INSTR
static size_t get_serial_utf16(uint16_t *out, size_t max_chars)
{
  char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
  pico_get_unique_board_id_string(id, sizeof(id));

  size_t n = strlen(id);
  if (n > max_chars) n = max_chars;
  for (size_t i = 0; i < n; i++) out[i] = (uint16_t) id[i];
  return n;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
  (void) langid;
  size_t chr_count;

  switch (index) {
    case STRID_LANGID:
      memcpy(&_desc_str[1], string_desc_arr[0], 2);
      chr_count = 1;
      break;

    case STRID_SERIAL:
      chr_count = get_serial_utf16(_desc_str + 1, 32);
      break;

    default: {
      if (index >= sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) return NULL;

      const char *str = string_desc_arr[index];
      if (str == NULL) return NULL;

      chr_count = strlen(str);
      size_t const max_count = sizeof(_desc_str) / sizeof(_desc_str[0]) - 1;
      if (chr_count > max_count) chr_count = max_count;

      for (size_t i = 0; i < chr_count; i++) _desc_str[1 + i] = (uint16_t) str[i];
      break;
    }
  }

  // first element: length in bytes (incl. header) | string descriptor type
  _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
  return _desc_str;
}
/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Ha Thach (tinyusb.org)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

//#include "bsp/board_api.h" -> "pico/stdlib.h" and "pico/unique_id.h"
#include <string.h>
#include "pico/stdlib.h" 
#include "pico/unique_id.h"
#include "tusb.h"
#include "class/usbtmc/usbtmc.h"
#include "class/usbtmc/usbtmc_device.h"

/* A combination of interfaces must have a unique product id, since PC will save device driver after the first plug.
 * Same VID/PID with different interface e.g MSC (first), then CDC (later) will possibly cause system error on PC.
 *
 * Auto ProductID layout's Bitmap:
 *   [MSB]         HID | MSC | CDC          [LSB]
 */
#define _PID_MAP(itf, n)  ( (CFG_TUD_##itf) << (n) ) //not sure what this does/ if it needs to change
//set VID, and PID 
#define USB_VID   0xCAFE //USBTMC device 
#define USB_PID   0x4014  
#define USB_BCD   0x0200

//--------------------------------------------------------------------+
// Device Descriptors
//--------------------------------------------------------------------+
tusb_desc_device_t const desc_device =
{
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = USB_BCD,
    .bDeviceClass       = TUSB_CLASS_UNSPECIFIED,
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

// Invoked when received GET DEVICE DESCRIPTOR
// Application return pointer to descriptor
uint8_t const * tud_descriptor_device_cb(void)
{
  return (uint8_t const *) &desc_device;
}

//--------------------------------------------------------------------+
// Configuration Descriptor
//--------------------------------------------------------------------+

#if defined(CFG_TUD_USBTMC)

// change TUD_USBTMC_PROTOCOL_USB488 to TUD_USBTMC_PROTOCOL_STD because USB488 not being used 
#  define TUD_USBTMC_DESC_MAIN(_itfnum,_bNumEndpoints, _bulkMaxPacketLength) \
     TUD_USBTMC_IF_DESCRIPTOR(_itfnum, _bNumEndpoints,  /*_stridx = */ 4u, TUD_USBTMC_PROTOCOL_STD), \
     TUD_USBTMC_BULK_DESCRIPTORS(/* OUT = */0x01, /* IN = */ 0x81, /* packet size = */_bulkMaxPacketLength)

#if CFG_TUD_USBTMC_ENABLE_INT_EP
// USBTMC Interrupt xfer always has length of 2, but we use epMaxSize=8 for
//  compatibility with mcus that only allow 8, 16, 32 or 64 for FS endpoints
#  define TUD_USBTMC_DESC(_itfnum, _bulkMaxPacketLength) \
     TUD_USBTMC_DESC_MAIN(_itfnum, /* _epCount = */ 3, _bulkMaxPacketLength), \
     TUD_USBTMC_INT_DESCRIPTOR(/* INT ep # */ 0x82, /* epMaxSize = */ 8, /* bInterval = */16u )
#  define TUD_USBTMC_DESC_LEN (TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN + TUD_USBTMC_INT_DESCRIPTOR_LEN)

#else

#  define TUD_USBTMC_DESC(_itfnum, _bulkMaxPacketLength) \
     TUD_USBTMC_DESC_MAIN(_itfnum, /* _epCount = */ 2u, _bulkMaxPacketLength)
#  define TUD_USBTMC_DESC_LEN (TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN)

#endif /* CFG_TUD_USBTMC_ENABLE_INT_EP */

#else
#  define USBTMC_DESC_LEN (0)
#endif /* CFG_TUD_USBTMC */

enum
{
  ITF_NUM_USBTMC,
  ITF_NUM_TOTAL
};


#define CONFIG_TOTAL_LEN    (TUD_CONFIG_DESC_LEN + TUD_USBTMC_DESC_LEN)

uint8_t const desc_fs_configuration[] =
{
  // Config number, interface count, string index, total length, attribute, power in mA
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

  TUD_USBTMC_DESC(ITF_NUM_USBTMC, /* _bulkMaxPacketLength = */ 64),
};

//deleted for some reason? should not change anything? 
#if TUD_OPT_HIGH_SPEED

uint8_t const desc_hs_configuration[] =
{
  // Config number, interface count, string index, total length, attribute, power in mA
  TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

  TUD_USBTMC_DESC(ITF_NUM_USBTMC, /* _bulkMaxPacketLength = */ 512),
};

// other speed configuration
uint8_t desc_other_speed_config[CONFIG_TOTAL_LEN];

// device qualifier is mostly similar to device descriptor since we don't change configuration based on speed
tusb_desc_device_qualifier_t const desc_device_qualifier =
{
  .bLength            = sizeof(tusb_desc_device_qualifier_t),
  .bDescriptorType    = TUSB_DESC_DEVICE_QUALIFIER,
  .bcdUSB             = USB_BCD,

  .bDeviceClass       = TUSB_CLASS_UNSPECIFIED,
  .bDeviceSubClass    = 0x00,
  .bDeviceProtocol    = 0x00,

  .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
  .bNumConfigurations = 0x01,
  .bReserved          = 0x00
};

// Invoked when received GET DEVICE QUALIFIER DESCRIPTOR request
// Application return pointer to descriptor, whose contents must exist long enough for transfer to complete.
// device_qualifier descriptor describes information about a high-speed capable device that would
// change if the device were operating at the other speed. If not highspeed capable stall this request.
uint8_t const* tud_descriptor_device_qualifier_cb(void)
{
  return (uint8_t const*) &desc_device_qualifier;
}

#endif

// Invoked when received GET CONFIGURATION DESCRIPTOR
// Application return pointer to descriptor
// Descriptor contents must exist long enough for transfer to complete
uint8_t const * tud_descriptor_configuration_cb(uint8_t index)
{
  (void) index; // for multiple configurations
#if TUD_OPT_HIGH_SPEED
  // Although we are highspeed, host may be fullspeed.
  return (tud_speed_get() == TUSB_SPEED_HIGH) ?  desc_hs_configuration : desc_fs_configuration;
#else
  return desc_fs_configuration;
#endif
}

//--------------------------------------------------------------------+
// String Descriptors
//--------------------------------------------------------------------+

// String Descriptor Index
enum {
  STRID_LANGID = 0,
  STRID_MANUFACTURER,
  STRID_PRODUCT,
  STRID_SERIAL,
};

// array of pointer to string descriptors
char const *string_desc_arr[] =
{
  (const char[]) { 0x09, 0x04 }, // 0: is supported language is English (0x0409)
  "TinyUSB",                     // 1: Manufacturer
  "TinyUSB Device",              // 2: Product
  NULL,                          // 3: Serials will use unique ID if possible
  "TinyUSB USBTMC",              // 4: USBTMC
};

static uint16_t _desc_str[32 + 1];

// added because board_usb_get_serial is defined in bsp/board_api.h that had to be removed 
static size_t get_serial_utf16(uint16_t *out, size_t max_chars)
{
  char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
  pico_get_unique_board_id_string(id, sizeof(id));
  size_t n = strlen(id);
  if (n > max_chars) n = max_chars;
  for (size_t i = 0; i < n; i++) out[i] = (uint16_t) id[i];
  return n;
}

// Invoked when received GET STRING DESCRIPTOR request
// Application return pointer to descriptor, whose contents must exist long enough for transfer to complete
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  (void) langid;
  size_t chr_count;

  switch ( index ) {
    case STRID_LANGID:
      memcpy(&_desc_str[1], string_desc_arr[0], 2);
      chr_count = 1;
      break;

    case STRID_SERIAL:
      chr_count = get_serial_utf16(_desc_str + 1, 32);
      break;

    default:
      // Note: the 0xEE index string is a Microsoft OS 1.0 Descriptors.
      // https://docs.microsoft.com/en-us/windows-hardware/drivers/usbcon/microsoft-defined-usb-descriptors

      if ( !(index < sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) ) return NULL;

      const char *str = string_desc_arr[index];

      // Cap at max char
      chr_count = strlen(str);
      size_t const max_count = sizeof(_desc_str) / sizeof(_desc_str[0]) - 1; // -1 for string type
      if ( chr_count > max_count ) chr_count = max_count;

      // Convert ASCII string into UTF-16
      for ( size_t i = 0; i < chr_count; i++ ) {
        _desc_str[1 + i] = str[i];
      }
      break;
  }

  // first byte is length (including header), second byte is string type
  _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));

  return _desc_str;
}




// /*
//  * usb_descriptors.c -- USBTMC (USB488) device, RP2350 full-speed.
//  * Derived from the TinyUSB usbtmc example (MIT license), with the BSP
//  * dependency (bsp/board_api.h) and the high-speed code removed.
//  */

// //#include "bsp/board_api.h" -> "pico/stdlib.h" and "pico/unique_id.h"
// #include <string.h>
// #include "pico/stdlib.h" 
// #include "pico/unique_id.h"
// #include "tusb.h"
// #include "class/usbtmc/usbtmc.h"
// #include "class/usbtmc/usbtmc_device.h"

// // VID/PID, descriptors that make the USB ennumerate as a USBTMC device?  
// #define USB_VID   0xCAFE
// #define USB_PID   0x4012  
// #define USB_BCD   0x0200

// // using Zadig to install WinUSB driver, (USB driver = software program that lets the operating system communicate w hardware 
// // through USB port), 

// //--------------------------------------------------------------------+
// // Device Descriptor
// //--------------------------------------------------------------------+
// tusb_desc_device_t const desc_device =
// {
//     .bLength            = sizeof(tusb_desc_device_t),
//     .bDescriptorType    = TUSB_DESC_DEVICE,
//     .bcdUSB             = USB_BCD,

//     // USBTMC puts its class codes in the INTERFACE descriptor, not here.
//     .bDeviceClass       = 0x00,
//     .bDeviceSubClass    = 0x00,
//     .bDeviceProtocol    = 0x00,

//     .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,

//     .idVendor           = USB_VID,
//     .idProduct          = USB_PID,
//     .bcdDevice          = 0x0100,

//     .iManufacturer      = 0x01,
//     .iProduct           = 0x02,
//     .iSerialNumber      = 0x03,

//     .bNumConfigurations = 0x01
// };

// uint8_t const * tud_descriptor_device_cb(void)
// {
//   return (uint8_t const *) &desc_device;
// }

// //--------------------------------------------------------------------+
// // Configuration Descriptor
// //--------------------------------------------------------------------+
// #define TUD_USBTMC_DESC_MAIN(_itfnum, _bNumEndpoints, _bulkMaxPacketLength) \
//   TUD_USBTMC_IF_DESCRIPTOR(_itfnum, _bNumEndpoints, /*_stridx=*/ 4u, TUD_USBTMC_PROTOCOL_STD), \
//   TUD_USBTMC_BULK_DESCRIPTORS(/*OUT=*/ 0x01, /*IN=*/ 0x81, _bulkMaxPacketLength)

// #if CFG_TUD_USBTMC_ENABLE_INT_EP
//   #define TUD_USBTMC_DESC(_itfnum, _bulkMaxPacketLength) \
//     TUD_USBTMC_DESC_MAIN(_itfnum, /*_epCount=*/ 3, _bulkMaxPacketLength), \
//     TUD_USBTMC_INT_DESCRIPTOR(/*INT ep#=*/ 0x82, /*epMaxSize=*/ 8, /*bInterval=*/ 16u)
//   #define TUD_USBTMC_DESC_LEN \
//     (TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN + TUD_USBTMC_INT_DESCRIPTOR_LEN)
// #else
//   #define TUD_USBTMC_DESC(_itfnum, _bulkMaxPacketLength) \
//     TUD_USBTMC_DESC_MAIN(_itfnum, /*_epCount=*/ 2, _bulkMaxPacketLength)
//   #define TUD_USBTMC_DESC_LEN \
//     (TUD_USBTMC_IF_DESCRIPTOR_LEN + TUD_USBTMC_BULK_DESCRIPTORS_LEN)
// #endif

// enum
// {
//   ITF_NUM_USBTMC,
//   ITF_NUM_TOTAL
// };

// #define CONFIG_TOTAL_LEN    (TUD_CONFIG_DESC_LEN + TUD_USBTMC_DESC_LEN)

// uint8_t const desc_fs_configuration[] =
// {
//   // Config number, interface count, string index, total length, attribute, power (mA)
//   TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN, 0x00, 100),

//   // RP2350 USB is full-speed: 64-byte bulk packets
//   TUD_USBTMC_DESC(ITF_NUM_USBTMC, 64),
// };

// uint8_t const * tud_descriptor_configuration_cb(uint8_t index)
// {
//   (void) index;
//   return desc_fs_configuration;
// }

// //--------------------------------------------------------------------+
// // String Descriptors
// //--------------------------------------------------------------------+
// enum {
//   STRID_LANGID = 0,
//   STRID_MANUFACTURER,
//   STRID_PRODUCT,
//   STRID_SERIAL,
//   STRID_USBTMC,
// };

// static char const *string_desc_arr[] =
// {
//   (const char[]) { 0x09, 0x04 },   // 0: English (0x0409)
//   "ECE362",                        // 1: Manufacturer
//   "ProtonScope",                   // 2: Product
//   NULL,                            // 3: Serial (generated from flash unique ID)
//   "ProtonScope USBTMC",            // 4: USBTMC interface
// };

// static uint16_t _desc_str[32 + 1];

// // Fill UTF-16 serial number from the RP2350's unique board ID.
// // VISA uses this in the resource name: USB0::0xCAFE::0x4010::<serial>::INSTR
// static size_t get_serial_utf16(uint16_t *out, size_t max_chars)
// {
//   char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
//   pico_get_unique_board_id_string(id, sizeof(id));

//   size_t n = strlen(id);
//   if (n > max_chars) n = max_chars;
//   for (size_t i = 0; i < n; i++) out[i] = (uint16_t) id[i];
//   return n;
// }

// uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
// {
//   (void) langid;
//   size_t chr_count;

//   switch (index) {
//     case STRID_LANGID:
//       memcpy(&_desc_str[1], string_desc_arr[0], 2);
//       chr_count = 1;
//       break;

//     case STRID_SERIAL:
//       chr_count = get_serial_utf16(_desc_str + 1, 32);
//       break;

//     default: {
//       if (index >= sizeof(string_desc_arr) / sizeof(string_desc_arr[0])) return NULL;

//       const char *str = string_desc_arr[index];
//       if (str == NULL) return NULL;

//       chr_count = strlen(str);
//       size_t const max_count = sizeof(_desc_str) / sizeof(_desc_str[0]) - 1;
//       if (chr_count > max_count) chr_count = max_count;

//       for (size_t i = 0; i < chr_count; i++) _desc_str[1 + i] = (uint16_t) str[i];
//       break;
//     }
//   }

//   // first element: length in bytes (incl. header) | string descriptor type
//   _desc_str[0] = (uint16_t) ((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
//   return _desc_str;
// }
// src/tusb_config.h
// Put this file DIRECTLY in src/ (next to usb_stage.h). Your platformio.ini has "-I src", so both your
// own code and the TinyUSB library build find this one file. Make sure no other tusb_config.h exists
// anywhere in the project (search the whole project, including .pio).
#ifndef TUSB_CONFIG_H_
#define TUSB_CONFIG_H_

#include "usb_stage.h"

#ifdef __cplusplus
extern "C" {
#endif

// ---- core settings
#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU            OPT_MCU_RP2040      // TinyUSB uses this value for RP2350 as well
#endif
#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS             OPT_OS_NONE
#endif
#ifndef CFG_TUSB_DEBUG
#define CFG_TUSB_DEBUG          0                   // set to 2 to make TinyUSB print every request it handles
#endif
#ifndef CFG_TUSB_RHPORT0_MODE
#define CFG_TUSB_RHPORT0_MODE   OPT_MODE_DEVICE
#endif
#ifndef CFG_TUD_ENABLED
#define CFG_TUD_ENABLED         1
#endif

#define CFG_TUD_ENDPOINT0_SIZE  64

// ---- classes
#define CFG_TUD_MSC             0
#define CFG_TUD_HID             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0

#if USB_STAGE == 1
// stage 1: serial port
#define CFG_TUD_CDC             1
#define CFG_TUD_CDC_EP_BUFSIZE  64
#define CFG_TUD_CDC_RX_BUFSIZE  256
#define CFG_TUD_CDC_TX_BUFSIZE  256
#define CFG_TUD_USBTMC          0
#else
// stage 2: USBTMC, plain (no USB488 subclass): fewer callbacks, no interrupt endpoint
#define CFG_TUD_CDC             0
#define CFG_TUD_USBTMC          1
#define CFG_TUD_USBTMC_ENABLE_488     0
#define CFG_TUD_USBTMC_ENABLE_INT_EP  0
#endif

#ifdef __cplusplus
}
#endif
#endif /* TUSB_CONFIG_H_ */
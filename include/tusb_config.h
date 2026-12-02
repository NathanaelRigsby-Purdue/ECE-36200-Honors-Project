// tusb_config.h  --  put this in include/  (or src/, but NOT both)
#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#ifdef __cplusplus
extern "C" {
#endif

//--------------------------------------------------------------------
// Common
//--------------------------------------------------------------------
// RP2350 uses the same TinyUSB port as RP2040 (this is also what pico-sdk does).
// tinyusb_build.py also passes this on the command line, hence the guard.
#ifndef CFG_TUSB_MCU
#define CFG_TUSB_MCU            OPT_MCU_RP2040
#endif

#define CFG_TUSB_RHPORT0_MODE   (OPT_MODE_DEVICE)   // single define, device only
#define CFG_TUD_ENABLED         1

#ifndef CFG_TUSB_DEBUG
#define CFG_TUSB_DEBUG          0
#endif

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN      __attribute__((aligned(4)))

//--------------------------------------------------------------------
// Device
//--------------------------------------------------------------------
#define CFG_TUD_ENDPOINT0_SIZE  64

// Only USBTMC is enabled. No CDC, so nothing else competes for the port.
#define CFG_TUD_CDC             0
#define CFG_TUD_MSC             0
#define CFG_TUD_HID             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0

#define CFG_TUD_USBTMC              1
#define CFG_TUD_USBTMC_ENABLE_488   0   // USB488 subclass (status byte / SRQ)
#define CFG_TUD_USBTMC_ENABLE_INT_EP 0  // interrupt-IN endpoint for SRQ

#ifdef __cplusplus
}
#endif

#endif /* _TUSB_CONFIG_H_ */
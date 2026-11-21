#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

#define CFG_TUSB_MCU                OPT_MCU_RP2040
#define CFG_TUSB_RHPORT0_MODE       OPT_MODE_DEVICE
#define CFG_TUD_ENABLED             1

// Enable USBTMC class
#define CFG_TUD_USBTMC              1
#define CFG_TUD_USBTMC_ENABLE_488   1   // Optional: enables IEEE-488.2 / SCPI support

#endif

#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

// Define MCU and Root Hub Port Mode
#define CFG_TUSB_MCU                OPT_MCU_RP2040 // Pico SDK uses RP2040 macro for RP2350 USB controller compatibility
#define CFG_TUSB_RHPORT0_MODE       OPT_MODE_DEVICE

// Enable Device Stack
#define CFG_TUD_ENABLED             1

// Enable CDC Class (1 virtual COM port)
#define CFG_TUD_CDC                 1

// CDC FIFO buffer sizes
#define CFG_TUD_CDC_RX_BUFSIZE      256
#define CFG_TUD_CDC_TX_BUFSIZE      256

#endif

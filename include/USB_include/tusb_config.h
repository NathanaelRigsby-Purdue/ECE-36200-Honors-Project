// code from tinyUSB example (C:\Users\sofia\.platformio\packages\framework-picosdk\lib\tinyusb\examples\device\usbtmc\src)
// dissable USB488 

#ifndef TUSB_CONFIG_H_
#define TUSB_CONFIG_H_

#ifdef __cplusplus
 extern "C" {
#endif

//--------------------------------------------------------------------+
// Board Specific Configuration
//--------------------------------------------------------------------+

// RHPort number used for device can be defined by board.mk, default to port 0
#ifndef BOARD_TUD_RHPORT
#define BOARD_TUD_RHPORT      0
#endif

// RHPort max operational speed can defined by board.mk
#ifndef BOARD_TUD_MAX_SPEED
#define BOARD_TUD_MAX_SPEED   OPT_MODE_DEFAULT_SPEED
#endif

//--------------------------------------------------------------------
// Common Configuration
//--------------------------------------------------------------------

// defined by compiler flags for flexibility
#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined
#endif

#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS           OPT_OS_NONE
#endif

#ifndef CFG_TUSB_DEBUG
#define CFG_TUSB_DEBUG        0
#endif

// Enable Device stack
#define CFG_TUD_ENABLED       1

// Default is max speed that hardware controller could support with on-chip PHY
#define CFG_TUD_MAX_SPEED     BOARD_TUD_MAX_SPEED

/* USB DMA on some MCUs can only access a specific SRAM region with restriction on alignment.
 * Tinyusb use follows macros to declare transferring memory so that they can be put
 * into those specific section.
 * e.g
 * - CFG_TUSB_MEM SECTION : __attribute__ (( section(".usb_ram") ))
 * - CFG_TUSB_MEM_ALIGN   : __attribute__ ((aligned(4)))
 */
#ifndef CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_SECTION
#endif

#ifndef CFG_TUSB_MEM_ALIGN
#define CFG_TUSB_MEM_ALIGN        __attribute__ ((aligned(4)))
#endif

//--------------------------------------------------------------------
// DEVICE CONFIGURATION
//--------------------------------------------------------------------

#ifndef CFG_TUD_ENDPOINT0_SIZE
#define CFG_TUD_ENDPOINT0_SIZE    64
#endif

//------------- CLASS -------------//

#define CFG_TUD_USBTMC                1
#define CFG_TUD_USBTMC_ENABLE_INT_EP  0 //dissables interrupt IN endpoints, only for USB488
#define CFG_TUD_USBTMC_ENABLE_488     0 // USB488 subclass (status byte / SRQ)

// dissable so only USBTMC is being used 
#define CFG_TUD_CDC             0
#define CFG_TUD_MSC             0
#define CFG_TUD_HID             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0

#ifdef __cplusplus
 }
#endif

#endif /* TUSB_CONFIG_H_ */

// // tusb_config.h  --  put this in include/  (or src/, but NOT both)
// #ifndef _TUSB_CONFIG_H_
// #define _TUSB_CONFIG_H_

// #ifdef __cplusplus
// extern "C" {
// #endif

// //--------------------------------------------------------------------
// // Common
// //--------------------------------------------------------------------
// // RP2350 uses the same TinyUSB port as RP2040 (this is also what pico-sdk does).
// // tinyusb_build.py also passes this on the command line, hence the guard.
// #ifndef CFG_TUSB_MCU 
// #define CFG_TUSB_MCU            OPT_MCU_RP2040
// #endif

// #define CFG_TUSB_RHPORT0_MODE   (OPT_MODE_DEVICE)   // single define, device only
// #define CFG_TUD_ENABLED         1

// #ifndef CFG_TUSB_DEBUG
// #define CFG_TUSB_DEBUG          0
// #endif

// #define CFG_TUSB_MEM_SECTION
// #define CFG_TUSB_MEM_ALIGN      __attribute__((aligned(4)))

// //--------------------------------------------------------------------
// // Device
// //--------------------------------------------------------------------
// #define CFG_TUD_ENDPOINT0_SIZE  64

// // Only USBTMC is enabled. No CDC, so nothing else competes for the port.
// #define CFG_TUD_CDC             0
// #define CFG_TUD_MSC             0
// #define CFG_TUD_HID             0
// #define CFG_TUD_MIDI            0
// #define CFG_TUD_VENDOR          0

// #define CFG_TUD_USBTMC              1
// #define CFG_TUD_USBTMC_ENABLE_488   0   // USB488 subclass (status byte / SRQ)
// #define CFG_TUD_USBTMC_ENABLE_INT_EP 0  // interrupt-IN endpoint for SRQ

// #ifdef __cplusplus
// }
// #endif

// #endif /* _TUSB_CONFIG_H_ */

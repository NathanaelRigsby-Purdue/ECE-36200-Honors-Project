import os
Import("env")

FRAMEWORK_DIR = env.PioPlatform().get_package_dir("framework-picosdk")

env.Append(
    CPPPATH=[
        os.path.join(FRAMEWORK_DIR, "lib", "tinyusb", "src"),
        os.path.join(FRAMEWORK_DIR, "src", "rp2_common", "pico_fix", "rp2040_usb_device_enumeration", "include"),
    ],
    CPPDEFINES=[
        ("CFG_TUSB_DEBUG", 0),
        ("CFG_TUSB_MCU", "OPT_MCU_RP2040"),
        ("CFG_TUSB_OS", "OPT_OS_PICO"),
        #("PICO_RP2040_USB_DEVICE_UFRAME_FIX", 1),
        #("PICO_RP2040_USB_DEVICE_ENUMERATION_FIX", 1),
        ("PICO_RP2350", 1),
    ]
)
env.BuildSources(
    os.path.join("$BUILD_DIR", "PicoSDKTinyUSB"),
    os.path.join(FRAMEWORK_DIR, "lib", "tinyusb", "src"),
    "+<*> -<portable> +<portable/raspberrypi>"
)
# env.BuildSources(
#     os.path.join("$BUILD_DIR", "PicoSDKPicoFix"),
#     os.path.join(FRAMEWORK_DIR, "src", "rp2_common", "pico_fix")
# )

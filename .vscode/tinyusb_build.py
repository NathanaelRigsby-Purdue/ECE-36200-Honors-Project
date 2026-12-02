import os
Import("env")

# Make sure OUR tusb_config.h is found first by the TinyUSB sources too
env.Prepend(
    CPPPATH=[
        env.subst("$PROJECT_INCLUDE_DIR"),
        env.subst("$PROJECT_SRC_DIR"),
    ]
)

FRAMEWORK_DIR = env.PioPlatform().get_package_dir("framework-picosdk")

env.Append(
    CPPPATH=[
        os.path.join(FRAMEWORK_DIR, "lib", "tinyusb", "src"),
        os.path.join(FRAMEWORK_DIR, "src", "rp2_common", "pico_fix", "rp2040_usb_device_enumeration", "include"),
    ],
    CPPDEFINES=[
        ("CFG_TUSB_DEBUG", 0),
        # RP2350 uses the same TinyUSB port as RP2040
        ("CFG_TUSB_MCU", "OPT_MCU_RP2040"),
        ("CFG_TUSB_OS", "OPT_OS_PICO"),
        # NOTE: the PICO_RP2040_USB_DEVICE_*_FIX defines were removed. Those are
        # workarounds for RP2040 silicon errata and must not be applied to RP2350.
    ]
)
env.BuildSources(
    os.path.join("$BUILD_DIR", "PicoSDKTinyUSB"),
    os.path.join(FRAMEWORK_DIR, "lib", "tinyusb", "src"),
    "+<*> -<portable> +<portable/raspberrypi>"
)
env.BuildSources(
    os.path.join("$BUILD_DIR", "PicoSDKPicoFix"),
    os.path.join(FRAMEWORK_DIR, "src", "rp2_common", "pico_fix")
)
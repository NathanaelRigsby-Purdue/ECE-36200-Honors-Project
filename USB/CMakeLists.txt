//Link tinyusb_device and tinyusb_board
cmake_minimum_required(VERSION 3.13)
include(pico_sdk_import.cmake)

project(rp2350_usb_rx C CXX ASM)
pico_sdk_init()

add_executable(rp2350_usb_rx main.c usb_descriptors.c)

# Include current directory so TinyUSB finds tusb_config.h
target_include_directories(rp2350_usb_rx PRIVATE ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(rp2350_usb_rx
    pico_stdlib
    tinyusb_device
    tinyusb_board
)

pico_add_extra_outputs(rp2350_usb_rx)

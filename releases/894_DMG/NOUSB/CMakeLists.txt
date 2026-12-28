cmake_minimum_required (VERSION 3.13)
include(${CMAKE_CURRENT_LIST_DIR}/../pico_sdk_import.cmake)
project(gb C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

add_executable(gb)

pico_add_linker_script_override_path(gb
    ${CMAKE_CURRENT_SOURCE_DIR}/../linker_overrides
)

pico_add_extra_outputs(gb)

pico_set_binary_type(gb copy_to_ram)

target_include_directories(gb PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/..
    ${CMAKE_CURRENT_LIST_DIR}/../gb_apu
    ${CMAKE_CURRENT_LIST_DIR}/../computer
    ${CMAKE_CURRENT_LIST_DIR}/../peanutgb
    ${CMAKE_CURRENT_LIST_DIR}/../display9225
)

target_compile_definitions(gb PRIVATE
    ENABLE_UART_DEBUGGING
    PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64
    PICO_PRINTF_SUPPORT_FLOAT=0
    PICO_PRINTF_SUPPORT_EXPONENTIAL=0
    USB_SUPPORT=0
)

target_compile_options(gb PRIVATE
    -O2                             # check if this affects the code..
    -Wdouble-promotion
    -Wfloat-conversion
    -Wall
    -Wextra
    -Winline
)

target_link_options(gb PRIVATE
     -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/gb.map
     -Wl,--print-memory-usage
)

target_link_libraries(gb
    pico_stdlib
    hardware_irq
    hardware_pio
    hardware_i2c
    hardware_pwm
    hardware_adc
    hardware_dma
    hardware_spi
    pico_multicore
#   tinyusb_host
#   tinyusb_board
)

target_sources(gb PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/../main.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../memory.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../rom/rom.c
    ${CMAKE_CURRENT_LIST_DIR}/../rom/ram.c
#    ${CMAKE_CURRENT_LIST_DIR}/../cartridge.c
    ${CMAKE_CURRENT_LIST_DIR}/../display9225/display9225.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../sound.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../fifocom.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../gb_apu/Blip_Buffer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../gb_apu/Gb_Apu.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../gb_apu/Gb_Oscs.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../gb_apu/Multi_Buffer.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../usb_support.cpp
    ${CMAKE_CURRENT_LIST_DIR}/../flash_support.cpp 
)

pico_generate_pio_header(gb
    ${CMAKE_CURRENT_LIST_DIR}/../display9225/display9225.pio
)

#pico_enable_stdio_usb(gb 0)
pico_enable_stdio_usb(gb 1)
pico_enable_stdio_uart(gb 0)

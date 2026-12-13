cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico CACHE STRING "Board type")

# 192000 is the supported release clock at the standard core voltage.
# 144000 and 240000 remain available for development builds: 144000 is a
# conservative fallback, and 240000 is a 1.25 V overclock whose stability
# depends on the individual Computer.
set(PLATES_CLOCK_KHZ 192000 CACHE STRING "RP2040 clock in kHz (144000, 192000, or 240000)")
if(NOT PLATES_CLOCK_KHZ MATCHES "^(144000|192000|240000)$")
    message(FATAL_ERROR "PLATES_CLOCK_KHZ must be 144000, 192000, or 240000")
endif()

include(pico_sdk_import.cmake)

project(plates C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

pico_sdk_init()

add_executable(plates
    src/main.cpp
    src/settings.cpp
    src/engines/va_engine.cpp
    src/engines/wavetable_engine.cpp
    src/engines/macro_engine.cpp
    src/engines/macro_port.c
)

target_include_directories(plates PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}
    ${CMAKE_CURRENT_LIST_DIR}/src
)

target_link_libraries(plates
    pico_stdlib
    pico_multicore
    pico_unique_id
    hardware_adc
    hardware_dma
    hardware_flash
    hardware_i2c
    hardware_irq
    hardware_pwm
    hardware_spi
    hardware_clocks
)

pico_add_extra_outputs(plates)

# Release builds run entirely from RAM. The full engine set is too large and
# too timing-sensitive for a stable 240 MHz XIP build. XIP remains available
# for development only (PLATES_COPY_TO_RAM=OFF).
option(PLATES_COPY_TO_RAM "Copy the firmware to RAM" ON)
if(PLATES_COPY_TO_RAM)
    pico_set_binary_type(plates copy_to_ram)
endif()

option(PLATES_SERIAL_TELEMETRY "Enable USB serial telemetry (may glitch audio)" OFF)
option(PLATES_BENCH_MODE "Build a USB-serial engine benchmark (no audio)" OFF)
if(PLATES_BENCH_MODE)
    pico_enable_stdio_usb(plates 1)
    target_compile_definitions(plates PRIVATE PLATES_BENCH_MODE=1)
elseif(PLATES_SERIAL_TELEMETRY)
    pico_enable_stdio_usb(plates 1)
    target_compile_definitions(plates PRIVATE PLATES_SERIAL_TELEMETRY=1)
else()
    pico_enable_stdio_usb(plates 0)
endif()
pico_enable_stdio_uart(plates 0)

target_compile_definitions(plates PRIVATE
    PLATES_CLOCK_KHZ=${PLATES_CLOCK_KHZ}
    PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64
)

target_compile_options(plates PRIVATE
    -Wall
    -Wextra
    -O3
)

target_link_options(plates PRIVATE
    -Wl,--print-memory-usage
)

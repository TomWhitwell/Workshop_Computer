cmake_minimum_required(VERSION 3.13)

# Keep the full redistribution notices beside generated firmware outputs.
configure_file("${CMAKE_CURRENT_LIST_DIR}/NOTICE.txt"
    "${CMAKE_CURRENT_BINARY_DIR}/NOTICE.txt" COPYONLY)

include(pico_sdk_import.cmake)

project(DubWarningSelfOscillation C CXX ASM)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

pico_sdk_init()

add_executable(DubWarningSelfOscillation
    main.cpp
)

target_include_directories(DubWarningSelfOscillation PRIVATE
    .
)

target_compile_options(DubWarningSelfOscillation PRIVATE
    -Wdouble-promotion
    -Wfloat-conversion
    -Wall
    -Wextra
)

target_compile_definitions(DubWarningSelfOscillation PRIVATE
    PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64
)

target_link_options(DubWarningSelfOscillation PRIVATE
    -Wl,--print-memory-usage
)

target_link_libraries(DubWarningSelfOscillation
    pico_stdlib
    pico_unique_id
    hardware_dma
    hardware_i2c
    hardware_pwm
    hardware_adc
    hardware_spi
    hardware_clocks
)

pico_enable_stdio_usb(DubWarningSelfOscillation 0)
pico_enable_stdio_uart(DubWarningSelfOscillation 0)
pico_set_binary_type(DubWarningSelfOscillation copy_to_ram)
pico_add_extra_outputs(DubWarningSelfOscillation)

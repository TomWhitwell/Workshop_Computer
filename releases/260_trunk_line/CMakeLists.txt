# TRUNK LINE - telephone / phone-phreak card for the Workshop Computer.
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico CACHE STRING "Board type")

include(pico_sdk_import.cmake)
project(trunk_line C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

add_executable(trunk_line
    main.cpp
    trunk_engine.cpp
)

target_compile_options(trunk_line PRIVATE -Wdouble-promotion -Wfloat-conversion -Wall -Wextra -O2)
target_link_options(trunk_line PRIVATE -Wl,--print-memory-usage)

# Essential on the Workshop Computer: prevents crash-on-reset from crystal
# startup timing.
target_compile_definitions(trunk_line PRIVATE PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64)

target_include_directories(trunk_line PUBLIC ${CMAKE_CURRENT_LIST_DIR})

target_link_libraries(trunk_line
    pico_unique_id pico_stdlib pico_multicore
    hardware_dma hardware_i2c hardware_pwm hardware_adc hardware_spi hardware_clocks
    hardware_flash
    tinyusb_host tinyusb_board
)

# Run from RAM: removes flash-cache jitter from the audio engine, and lets the
# engine be paused safely for the occasional flash slot save.
pico_set_binary_type(trunk_line copy_to_ram)

pico_add_extra_outputs(trunk_line)

add_custom_command(TARGET trunk_line POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE_DIR:trunk_line>/trunk_line.uf2"
        "${CMAKE_CURRENT_LIST_DIR}/trunk_line.uf2"
    COMMENT "Copying trunk_line.uf2 to release folder")

# USB stdio OFF - it would fight the USB host stack for the single controller.
pico_enable_stdio_usb(trunk_line 0)
pico_enable_stdio_uart(trunk_line 0)

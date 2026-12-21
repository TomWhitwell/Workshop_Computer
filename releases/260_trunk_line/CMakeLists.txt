# TRUNK LINE - telephone / phone-phreak card for the Music Thing Modular
# Workshop Computer.
cmake_minimum_required(VERSION 3.13)
set(PICO_BOARD pico CACHE STRING "Board type")

include(pico_sdk_import.cmake)
project(trunk_line C CXX ASM)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# --- TinyUSB version check ---------------------------------------------------
# Streaming WAV audio from a USB stick needs TinyUSB 0.21 or later, whose
# double-buffered RP2040 host transfers reach ~1MB/s. Older TinyUSB manages only
# ~64kB/s, far too slow for audio. Point at a newer copy with
# -DPICO_TINYUSB_PATH=/path/to/tinyusb if the SDK's bundled copy is older.
if (PICO_TINYUSB_PATH)
	set(_tinyusb_dir ${PICO_TINYUSB_PATH})
else()
	set(_tinyusb_dir ${PICO_SDK_PATH}/lib/tinyusb)
endif()
set(_tinyusb_major 0)
set(_tinyusb_minor 0)
if (EXISTS ${_tinyusb_dir}/src/tusb_option.h)
	file(STRINGS ${_tinyusb_dir}/src/tusb_option.h _tinyusb_ver REGEX "^#define TUSB_VERSION_(MAJOR|MINOR) ")
	foreach(_line ${_tinyusb_ver})
		if (_line MATCHES "TUSB_VERSION_MAJOR +([0-9]+)")
			set(_tinyusb_major ${CMAKE_MATCH_1})
		elseif (_line MATCHES "TUSB_VERSION_MINOR +([0-9]+)")
			set(_tinyusb_minor ${CMAKE_MATCH_1})
		endif()
	endforeach()
endif()
if (_tinyusb_major LESS 1 AND _tinyusb_minor LESS 21)
	if (EXISTS ${_tinyusb_dir}/src/tusb_option.h)
		set(_tinyusb_found "found ${_tinyusb_major}.${_tinyusb_minor}")
	else()
		set(_tinyusb_found "found no TinyUSB (src/tusb_option.h is missing)")
	endif()
	message(FATAL_ERROR "trunk_line needs TinyUSB 0.21 or later, but ${_tinyusb_found} in ${_tinyusb_dir}. Configure with -DPICO_TINYUSB_PATH=/path/to/tinyusb to build it (use an absolute path or $HOME; a ~ is not expanded inside -D options).")
endif()

add_executable(trunk_line
    main.cpp
    trunk_engine.cpp
    diskio.c
    fatfs/ff.c
    fatfs/ffunicode.c
)

target_compile_options(trunk_line PRIVATE -Wdouble-promotion -Wfloat-conversion -Wall -Wextra -O2)
target_link_options(trunk_line PRIVATE -Wl,--print-memory-usage)

# Essential on the Workshop Computer: prevents crash-on-reset from crystal
# startup timing.
target_compile_definitions(trunk_line PRIVATE PICO_XOSC_STARTUP_DELAY_MULTIPLIER=64)

target_include_directories(trunk_line PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_include_directories(trunk_line PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fatfs)

target_link_libraries(trunk_line
    pico_unique_id pico_stdlib pico_multicore
    hardware_dma hardware_i2c hardware_pwm hardware_adc hardware_spi hardware_clocks
    hardware_flash
    tinyusb_host tinyusb_board
)

# Run from RAM: removes flash-cache jitter from the audio engine.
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

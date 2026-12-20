#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "pico/flash.h"
#include "flash_support.h"
#include "usb_support.h"
#include <stdio.h>

constexpr uint32_t WRITE_SIZE_RAM = sizeof(ram);
constexpr uint32_t TIME_OUT = 1000000;

struct flash_write_params {
    uint32_t offset;
    const uint8_t *data;
};

// from program

static void write_flash_callback(void *param)
{
    auto *p = static_cast<flash_write_params *>(param);

    flash_range_erase(p->offset, WRITE_SIZE_RAM);
    flash_range_program(p->offset, p->data, WRITE_SIZE_RAM);
}

void save_ram_to_flash()
{
    #if USB_SUPPORT == 0
    printf("saving! ... \n");
    #endif 
    flash_write_params params {
        static_cast<uint32_t>(
            reinterpret_cast<uintptr_t>(xram) - XIP_BASE
        ),
        ram
    };

    int rc = flash_safe_execute(
        write_flash_callback,
        &params,
        TIME_OUT
    );

    if (rc != PICO_OK) {
        // Handle error
        #if USB_SUPPORT == 0
            printf("error! %d \n",rc);
        #endif
    }
}

/// from menu

static void write_cluster_callback(void *param)
{
    auto *p = static_cast<flash_write_params *>(param);

    flash_range_erase(p->offset, 4096);
    flash_range_program(p->offset, p->data, 4096);
}

bool qspi_write(uint32_t address, const void* buffer, uint32_t size)
{
    if (size != 4096 ||
        address % 4096 != 0 ||
        buffer == nullptr)
        return false;

    flash_write_params params {
        address - XIP_BASE,
        static_cast<const uint8_t*>(buffer)
    };

    return flash_safe_execute(
        write_cluster_callback,
        &params,
        TIME_OUT
    ) == PICO_OK;
}

#pragma once
#include "memory.h"

void save_ram_to_flash();
bool qspi_write(uint32_t address, const void* buffer, uint32_t size);
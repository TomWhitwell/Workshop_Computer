#pragma once
#include <cstdint>

extern "C" {
   	extern const char __flash_binary_start;
   	extern const char __flash_binary_end;
}

inline const uintptr_t flash_start = reinterpret_cast<uintptr_t>(&__flash_binary_start);
inline const uintptr_t flash_end =   reinterpret_cast<uintptr_t>(&__flash_binary_end);

// First sector boundary after the firmware image
inline const uintptr_t first_free_sector = (flash_end + 4095u) & ~uintptr_t(4095u);

#include "memory.h"
#include <cstring>

// Memory allocations
alignas(4) uint8_t shadowAPU[0x40];
alignas(4) uint8_t wram[0x2000];
alignas(4) uint8_t vram[0x2000];


#if FASTROM0 == 1
alignas(4) uint8_t rom_bank0[0x4000];   // first rom bank (16kb) placed in SRAM for speed
#endif

#if BIGRAM == 1
alignas(4) uint8_t ram[0x20000];        // 128kb save ram
#else
alignas(4) uint8_t ram[0x8000];         // first 32k of save ram is writable (hack)
#endif

void init_memory() {
    #if FASTROM0 == 1
    memcpy(rom_bank0, rom, sizeof(rom_bank0));
    #endif

	memcpy(ram,xram,sizeof(ram));
}

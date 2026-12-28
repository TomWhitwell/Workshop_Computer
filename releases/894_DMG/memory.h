#pragma once
#include <cstdint>

#define FASTROM0 0 // this is not actually faster, according to benchmarks
#define BIGRAM 1    // big chunk of cart ram if enough SRAM 


#if BIGRAM == 1
constexpr uint32_t  SET_RAM_SIZE = 0x20000;  // 128kb of cart ram is writable if enough SRAM 
#else
constexpr uint32_t  SET_RAM_SIZE = 0x8000;   // first 32k of save ram is writable (hack), remainder is readable
#endif

#if FASTROM0 == 1
extern          uint8_t rom_bank0[];
#endif 


constexpr uint32_t  MAX_ROM_SIZE = (1024*1024);

extern "C" const    uint8_t xram[0x20000];
extern "C" const    uint8_t rom[MAX_ROM_SIZE];
extern              uint8_t ram[SET_RAM_SIZE];
extern              uint8_t shadowAPU[0x40];
extern              uint8_t wram[0x2000];
extern              uint8_t vram[0x2000];

void init_memory();

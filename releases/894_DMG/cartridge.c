#include "pico.h"

// empty 1MB rom
alignas(4096) const unsigned char rom[1024 * 1024] __in_flash("data") = {
    [0 ... (1024 * 1024 - 1)] = 0xFF
};

// empty 128kb cartridge ram
alignas(4096) const unsigned char xram[4 * 0x8000] __in_flash("data") = {
    [0 ... (4 * 0x8000 - 1)] = 0xFF
};

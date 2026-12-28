#pragma once

#include <cstdint>

// Plain 32-bit volatile fields shared between cores. The RP2040 has no data
// cache, and aligned 32-bit loads/stores are atomic, so each field can be read
// or written independently without a lock. They are diagnostic only: they
// never feed the audio path.
struct Telemetry
{
	volatile uint32_t block_us_last = 0;
	volatile uint32_t block_us_max = 0;
	volatile uint32_t block_deadline_us = 0;
	volatile uint32_t blocks_rendered = 0;
	volatile uint32_t overruns = 0;
	volatile uint32_t underruns = 0;
	volatile uint32_t core0_us_last = 0;
	volatile uint32_t core0_us_max = 0;
};

extern Telemetry g_telemetry;

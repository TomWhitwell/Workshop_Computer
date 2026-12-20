#include "fifocom.h"

alignas(4) uint32_t fifobuffer_c[256] = {};
alignas(4) uint16_t fifobuffer_d[256] = {};

volatile uint8_t fifo_readhead = 0;
volatile uint8_t fifo_writehead = 0;
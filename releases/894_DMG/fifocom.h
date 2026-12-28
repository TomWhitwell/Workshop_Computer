#pragma once

#include<cstdint>
#include "hardware/sync.h"
#include<stdio.h>

extern uint32_t fifobuffer_c[256];
extern uint16_t fifobuffer_d[256];

volatile extern uint8_t fifo_readhead;
volatile extern uint8_t fifo_writehead;

inline __attribute__((always_inline)) 
bool push_in_fifo(uint32_t value1, uint16_t value2) {
    if ((uint8_t)(fifo_writehead-fifo_readhead)>=0x80) return false;
    fifobuffer_c[fifo_writehead] = value1; // timestamp counter
    fifobuffer_d[fifo_writehead] = value2; // data 
    __dmb();
    ++fifo_writehead;
    return true;
}

// no longer used..
inline __attribute__((always_inline))
bool pull_from_fifo(uint32_t &value1, uint16_t &value2) {
    if (fifo_writehead == fifo_readhead) return false; // nothing to read
    __dmb();
    value1 = fifobuffer_c[fifo_readhead];
    value2 = fifobuffer_d[fifo_readhead];
    __dmb();
    ++fifo_readhead;
    return true;
}

// always call the following two in pairs
inline __attribute__((always_inline))
bool fifo_peek(uint32_t &value) {
    if (fifo_writehead == fifo_readhead) return false;
    __dmb();
    value = fifobuffer_c[fifo_readhead];
    return true;
}

inline __attribute__((always_inline))
void fifo_consume(uint16_t &value) {
    value = fifobuffer_d[fifo_readhead];
    __dmb();
    ++fifo_readhead;
}

// not used
inline __attribute__((always_inline))
bool check_fifo_empty() {
    return (fifo_writehead == fifo_readhead); 
}

// not used
inline __attribute__((always_inline))
void clear_fifo() {
    __dmb();
    fifo_readhead = fifo_writehead;
}

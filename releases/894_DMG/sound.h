#pragma once
#include <stdint.h>

#include "Gb_Apu.h"
#include "Multi_Buffer.h"
#include <numeric>

extern Gb_Apu apu;
extern Stereo_Buffer buf;

constexpr uint32_t AUDIO_BLOCK_SIZE = 32; // in stereo sample pairs (int16,int16)
constexpr uint32_t LATENCY = 70224>>3; // in cpu ticks

constexpr uint32_t QUEUESIZE = 128;
constexpr uint32_t BOUNCE_BACK = 3; // shift in audio when there is underflow
constexpr uint32_t OUTPUT_BUFFER_SIZE = QUEUESIZE*AUDIO_BLOCK_SIZE; // in stereo samples, must be significantly larger than block size and allow at least for LATENCY
constexpr uint32_t META_BLOCK_SIZE = 2; // size of metadata ring buffer
constexpr uint32_t OUTPUT_METABUFFER_SIZE = QUEUESIZE*META_BLOCK_SIZE;

constexpr uint32_t INTERFACE_MASK = (32 - 1); // update the interface every 32 blocks (mask 0xb11111)

constexpr uint32_t SAMPLE_RATE = 48000;
constexpr uint32_t GB_CLOCK_RATE = 4194304;

extern int16_t out_buf[];
extern uint32_t meta_buf[];

void init_audio();

extern volatile uint32_t sampleCount;
extern volatile uint32_t audio_writehead;
extern volatile uint32_t audio_readhead;
extern volatile uint32_t audio_time;
extern volatile uint32_t underflow;

extern uint32_t store_trigger;

extern int pitchshift;

// inline the writes to Blargg
inline __attribute__((always_inline))
void audio_write_internal(uint_fast32_t counter, uint16_t addr, uint8_t data){ apu.write_register(counter,addr,data); }

// oscilator getters
inline __attribute__((always_inline))  uint16_t osc1_freq() { return apu.osc1_freq(); }
inline __attribute__((always_inline))  uint16_t osc2_freq() { return apu.osc2_freq(); }

// forward declations for sound_func.h
void audio_write(uint16_t addr, const uint8_t val);
uint8_t audio_read(uint16_t addr);

// convert samples to clock ticks
constexpr uint32_t DIVISOR = std::gcd(GB_CLOCK_RATE, SAMPLE_RATE);
constexpr uint32_t TICK_NUM = GB_CLOCK_RATE / DIVISOR;
constexpr uint32_t TICK_DEN = SAMPLE_RATE / DIVISOR;
inline __attribute__((always_inline))
uint32_t sound_ticks_needed(uint32_t samples) { return  (samples * TICK_NUM + TICK_DEN - 1u) / TICK_DEN; }

//v/oct LUT
constexpr float C1_HZ = 65.4063913f;
constexpr int32_t CV_OFFSET_MV = 0;
constexpr int32_t table_multiplier = 2; // freq can be represented int15_t, this ensures we pack it int16_t while bit 0 remains unused (to store triggers)
void init_gb_freq_lut();
extern int16_t freq_to_mv[];

// LUT for pitch shift knob
extern const uint16_t pitch_table[];

// LU function, transpose -5 to 0 octaves based on knob, int math for speed
inline __attribute__((always_inline)) 
int16_t freq_transpose(int value)
{
    if (value >= 2560) return 0;
    return table_multiplier * (-5000 + ((value >> 9) * 1000));
}

/* ======================================================
//
//  Class that implements an ILI9225 display driver
//  for RP2040 using a PIO encoder and a hardware decoder
//
//  This class implements the following protocol.
//  - Use the TX/RX pins, both configured as outputs, 
//      on the workshop computer to encode four different 
//      states (00,01,10,11) through two lines.
//
//  On the decoder side: 
//  - State 00: decoder sets set CS and DC lines high
//  - States 01/10: latch or clear the data bit
//  - State 11 decoder sends a clock pulse. 
//  - States 01/10/11 pulls CS low, and a counter starts 
//      that pulls DC low after 9 clock pulses. 
// 
//  This protocol allows one to write commands and data
//  over 4 wire SPI (CS,DC,DATA,CLOCK) using two lines.
//
//  Usage:
//  - Initialise() => initialise an ILI9225 LCD display 
//  - ClearScreen()
//  - Check_PIO_interrupt() => make sure the PIO is done 
//              with the previous operation
//  - WriteStream(WORDS) => set up the PIO for a stream
//              of pixel data of length WORDS 
//  - WriteFrame(buffer, len) => send pixel data in 
//                       buffer of length len (in WORDS) 
//  - Note! The PIO interrupt will trigger when the full
//                    stream of WORDS length is written
// 
//  The circuit decoder uses three ICs:
//   SN74H00N - NAND gates
//   SN74H14N = Hex inverter
//   4017 Decade counter with inhibit.
//
//  See schematic in ILI9225_hardware.pdf
//
//  MIT license
//
========================================================*/

#pragma once
#include <cstdint>
#include <cstddef>
#include "hardware/pio.h"
#include "pico/platform.h"
#include "hardware/dma.h"

// set up the framebuffer and pixel size
// pixel size for ILI9225
using Pixel_t = uint16_t;

// pins used for PIO (TX, RX on workshop computer)
#define DATA 1
#define COMP 0

// framebuffer and viewport defaults within the ILI LCD display
constexpr size_t WINDOW_WIDTH   = 160;  // viewport width
constexpr size_t WINDOW_HEIGHT  = 144;  // viewport heighth
constexpr size_t WINDOW_XOFFSET = 8;    // viewport x-corner
constexpr size_t WINDOW_YOFFSET = 38;   // viewport y-corner

// derived constants
constexpr size_t SCREEN_BYTES = WINDOW_WIDTH*WINDOW_HEIGHT * sizeof(Pixel_t);


// Class implementation:
class Display9225
{
    public:

    // NOTE: make sure framebuffer can be transferred as 32-bits words by DMA (alignment and size) 
    Display9225();

    // Startup commands
    void Initialise();
    void ClearScreen();

     // set up the viewport
    void SetViewPort(uint32_t x0 = WINDOW_XOFFSET, uint32_t y0 = WINDOW_YOFFSET, uint32_t xw = WINDOW_WIDTH, uint32_t yh = WINDOW_HEIGHT);
    void SetOrigin(uint32_t x0 = WINDOW_XOFFSET, uint32_t y0 = WINDOW_YOFFSET);
 
    // low-level: write 8 bit register and 16 bit value (function is blocking)
    void WriteRegister(uint8_t reg, uint16_t value);    

    // low-level: send write command, to be followed by data (function is non-blocking)
    void WriteStream(uint32_t longwords = SCREEN_BYTES>>2);
    
    // write a (fragment) of the framebuffer of data over SPI using DMA
    // function waits for DMA fifo to be ready at start, 
    // however function is non-blocking:
    // this means data can be written continuously. 
    // 
    // First set set viewport and origin, subsequently 
    // send WriteStream command at least once;
    // then write data (e.g. a full framebuffer) 
    // see "flash_frame" for an example
    // 
    // NOTE: caller responsible for sending a buffer that can be written as 32 bit words!
    //       make sure the framebuffer can be transferred as 32-bits words by DMA (alignment and size)
    bool WriteFrame(const Pixel_t* buffer, const uint32_t len = SCREEN_BYTES>>2); 

    // check interrupt to see if the send has completed
    bool Check_PIO_interrupt() { return transfer_complete; } // true if PIO ready

    // check interrupt to see if the send has completed
    bool Check_DMA_interrupt();

    // just an example
    void FlashFrame();


    private:
    // SPI bus clock speed
    static constexpr float pio_clock_divider = 1.0f; 

    // PIO
    PIO pio = pio0;
    static constexpr uint32_t sm = 0;
    uint32_t offset = 0;

    // pio program offsets
    static constexpr uint32_t offset_send_data = 0;
    static constexpr uint32_t offset_send_command = 3;
    static constexpr uint32_t offset_send_register = 9;

     // DMA
    uint32_t lcd_dma = 0;

    // Shared interrupt state (single display)
    static volatile bool transfer_complete;

    // PIO IRQ
    static void __isr pio_irq_handler();

    // Internal operations
    void setup_pio_transaction();
    void WaitForPIO() { while (!transfer_complete) {tight_loop_contents();} }

    void Encoder_SPI_init();
    void Encoder_DMA_init();
    
    void PowerOn();
    void Reset();
    void PowerCont();

}; // end class


inline __attribute__((always_inline))
bool Display9225::Check_DMA_interrupt() { return dma_channel_is_busy(lcd_dma); }

inline __attribute__((always_inline))
bool Display9225::WriteFrame(const Pixel_t* buffer, const uint32_t len) {
    
    while (Check_DMA_interrupt()) { // wait for DMA to be ready
        tight_loop_contents();
    }

    const uint32_t* packed = reinterpret_cast<const uint32_t*>(buffer);

    dma_channel_set_read_addr(lcd_dma, packed, false);
    dma_channel_set_trans_count(lcd_dma, len, true);

    return true;
}

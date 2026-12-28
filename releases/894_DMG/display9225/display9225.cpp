// License: MIT

#include "display9225.h"
#include "hardware/pio.h"
#include "hardware/clocks.h"
#include "display9225.pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "pico/stdlib.h"
#include "pico/platform.h"

// because the way the PIO is set up, all the words that 
// are shifted over the TX/RX pins need to be reversed.
#include "display9225_reverse_bits.h"

constexpr Pixel_t colour_red = static_cast<Pixel_t>(reverse_bits<16>(0xF800));

// ======= Class implementation ==========================

// IRQ handler
volatile bool Display9225::transfer_complete = false;

void __isr Display9225::pio_irq_handler()
{
    if (pio_interrupt_get(pio0, 0))
    {
        pio_interrupt_clear(pio0, 0);
        transfer_complete = true;
    }
}


// constructor
Display9225::Display9225()
{
}

// transaction helper
void Display9225::setup_pio_transaction() {
    pio_sm_clear_fifos(pio, sm);
    pio_interrupt_clear(pio, 0);
    transfer_complete = false;
}

// low level
void Display9225::WriteRegister(uint8_t reg, uint16_t value)
{
    uint32_t word = reverse_bits( ((uint32_t)reg << 16) | value );

    // clear fifo, interrupt flag, transfer flag
    setup_pio_transaction();

    // put PIO in "send register" state
    pio_sm_exec(pio, sm, pio_encode_jmp(offset + offset_send_register));
    pio_sm_put_blocking(pio, sm, word);

    // PIO generates interupt when done.
    WaitForPIO();
}

// low level
void Display9225::WriteStream(uint32_t longwords)
{
    // clear fifo, interrupt flag, transfer flag
    setup_pio_transaction();

    // put PIO in "send command" state
    pio_sm_exec(pio, sm, pio_encode_jmp(offset + offset_send_command));

    // put in fifo number of bits to stream is command byte (8 bits) plus words*32 minus 1
    pio_sm_put_blocking(pio, sm, (longwords<<5)+7); // number of bits (length of command + 32-bit words - 1)

    // put in fifo the write stream command 0x22
    pio_sm_put_blocking(pio, sm, reverse_bits((uint32_t)(0x22)));
}

// initialise
void __in_flash() Display9225::PowerOn()
{
    // Note: the ILI startup sequence is documented here and is identical for many drivers:
    // https://www.displayengineer.com/driver-ic/ili9225
    //
    // The licensing of those drivers ranges from FreeBSD to BSD to GPLv3
  
    // we follow e.g. exactly the sequence here: https://github.com/Nkawu/TFT_22_ILI9225/blob/master/src/TFT_22_ILI9225.cpp
    // (that file is licenced GPL v3)

    // 1. POWER DOWN
    // Set power-control registers to zero before configuring the controller.
    WriteRegister(0x10, 0x0000); // Power control 1: disable power circuits
    WriteRegister(0x11, 0x0000); // Power control 2
    WriteRegister(0x12, 0x0000); // Power control 3
    WriteRegister(0x13, 0x0000); // Power control 4
    WriteRegister(0x14, 0x0000); // Power control 5
    sleep_ms(40);                // Allow power circuits to settle

    // 2. POWER-ON SEQUENCE
    // Configure internal voltage generation and ramp up the display power.
    WriteRegister(0x11, 0x0018); // Configure power supply
    WriteRegister(0x12, 0x6121); // Configure internal voltage levels
    WriteRegister(0x13, 0x006F); // Configure power supply
    WriteRegister(0x14, 0x495F); // Configure power supply
    WriteRegister(0x10, 0x0800); // Enable power circuit
    sleep_ms(10);  

    WriteRegister(0x11, 0x103B); // Increase power to operating level
    sleep_ms(50);                // Wait for voltages to stabilize
}

void __in_flash() Display9225::Reset()
{
    // Software reset of ILI9225 - this seems to make reboots of the pico feasible.
    WriteRegister(0x28, 0x00CE);
    sleep_ms(50);
}

void __in_flash()  Display9225::PowerCont()
{
    // we continue exactly the sequence here: https://github.com/Nkawu/TFT_22_ILI9225/blob/master/src/TFT_22_ILI9225.cpp

     // 3. BASIC DISPLAY CONFIGURATION
    WriteRegister(0x01, 0x011C); // Driver output: scan direction and panel drive
    WriteRegister(0x02, 0x0100); // LCD driving waveform configuration
    WriteRegister(0x03, 0x1030); // Entry mode: memory addressing and color mode
    WriteRegister(0x07, 0x0000); // Display control: keep display disabled initially
    WriteRegister(0x08, 0x0808); // Set front/back porch timing
    WriteRegister(0x0B, 0x1100); // Frame cycle / line timing
    WriteRegister(0x0C, 0x0000); // Interface and RGB/display control
    WriteRegister(0x0F, 0x0D01); // Oscillator configuration
    WriteRegister(0x15, 0x0020); // Power-related configuration

    // 4. INITIAL GRAM ADDRESS
    // GRAM is the display's internal pixel memory.
    // Set the current drawing position to the origin.
    WriteRegister(0x20, 0x0000); // Horizontal GRAM address
    WriteRegister(0x21, 0x0000); // Vertical GRAM address

    // 5. DISPLAY WINDOW / SCAN CONFIGURATION
    // Configure the vertical scrolling and display-area parameters.
    WriteRegister(0x30, 0x0000); // Partial-display / scan parameter
    WriteRegister(0x31, 0x00DB); // Display-area boundary parameter
    WriteRegister(0x32, 0x0000); // Partial-display parameter
    WriteRegister(0x33, 0x0000); // Partial-display parameter
    WriteRegister(0x34, 0x00DB); // Display-area boundary parameter
    WriteRegister(0x35, 0x0000); // Partial-display parameter

    // 6. GAMMA CORRECTION
    // Adjust the LCD's grayscale response and color appearance.
    // These values affect visual output, not pixel coordinates.
    WriteRegister(0x50, 0x0000); // Gamma correction setting 1
    WriteRegister(0x51, 0x0808); // Gamma correction setting 2
    WriteRegister(0x52, 0x080A); // Gamma correction setting 3
    WriteRegister(0x53, 0x000A); // Gamma correction setting 4
    WriteRegister(0x54, 0x0A08); // Gamma correction setting 5
    WriteRegister(0x55, 0x0808); // Gamma correction setting 6
    WriteRegister(0x56, 0x0000); // Gamma correction setting 7
    WriteRegister(0x57, 0x0A00); // Gamma correction setting 8
    WriteRegister(0x58, 0x0710); // Gamma correction setting 9
    WriteRegister(0x59, 0x0710); // Gamma correction setting 10

    // 7. ENABLE THE DISPLAY
    WriteRegister(0x07, 0x0012); // Enable display output
    sleep_ms(50);                // Allow the panel to become active
    WriteRegister(0x07, 0x1017); // Final display-control configuration
}

// set up the PIO for SPI
void __in_flash() Display9225::Encoder_SPI_init()
{
    offset = pio_add_program(pio, &spi_encoder_program);

    pio_sm_config config = spi_encoder_program_get_default_config(offset);

    sm_config_set_set_pins(&config, COMP, 2);
    sm_config_set_out_shift(&config, true, false, 32);
    sm_config_set_clkdiv(&config, pio_clock_divider);

    pio_sm_init(pio, sm, offset + offset_send_data, &config); // skip the 1st 10 instructions

    pio_sm_set_consecutive_pindirs(pio, sm, COMP, 2, true);

    pio_sm_set_pins_with_mask(pio, sm, 0u << COMP, 3u << COMP);

    pio_gpio_init(pio, COMP);
    pio_gpio_init(pio, DATA);

    pio_sm_set_enabled(pio, sm, true);

    // enable interrupt:
    pio_set_irq0_source_enabled(pio, pis_interrupt0, true);
    irq_set_exclusive_handler(PIO0_IRQ_0,pio_irq_handler);
    irq_set_priority(PIO0_IRQ_0, 64); // low priority
    irq_set_enabled(PIO0_IRQ_0, true);
}

// set up the DMA
void __in_flash() Display9225::Encoder_DMA_init()
{
    lcd_dma = dma_claim_unused_channel(true);

    dma_channel_config dc = dma_channel_get_default_config(lcd_dma);

    channel_config_set_transfer_data_size(&dc, DMA_SIZE_32);
    channel_config_set_read_increment(&dc, true);
    channel_config_set_write_increment(&dc, false);

    channel_config_set_dreq(&dc, pio_get_dreq(pio, sm, true));

    dma_channel_configure(lcd_dma, &dc, &pio->txf[sm], nullptr, 0, false);   
}

// high level method for blacking out the screen
void __in_flash() Display9225::ClearScreen()
{
    // Full ILI9225 display: 176 x 220
    WriteRegister(0x36, 175); // X end
    WriteRegister(0x37, 0);   // X start
    WriteRegister(0x38, 219); // Y end
    WriteRegister(0x39, 0);   // Y start

    WriteRegister(0x20, 0);   // X cursor
    WriteRegister(0x21, 0);   // Y cursor

    // prepare to put a stream of 32-bit words in the fifo
    uint32_t number_of_words = (176*220*sizeof(Pixel_t))>>2;
    WriteStream(number_of_words);
    
    for(size_t i = 0; i < number_of_words; i++)
    {
        pio_sm_put_blocking(pio, sm, (uint32_t)0);
    }
    
    WaitForPIO(); // PIO generates interupt when done.
}


void __in_flash() Display9225::Initialise()
{
    // start the encoder
    Encoder_SPI_init(); 

    // display power up sequence, uses the encoder
    PowerOn();
    Reset();
    PowerOn();
    PowerCont();

    // clear the screen
    ClearScreen(); 

    // start DMA
    Encoder_DMA_init();  // enable DMA

    // set the viewport
    SetViewPort();

    // write an initial frame
    //FlashFrame();
}


void __in_flash() Display9225::SetViewPort(uint32_t x0, uint32_t y0, uint32_t xw, uint32_t yh)
{
    WriteRegister(0x36, x0+xw-1);
    WriteRegister(0x37, x0);  
    WriteRegister(0x38, yh+y0-1); 
    WriteRegister(0x39, y0);  
}


void Display9225::SetOrigin(uint32_t x0, uint32_t y0)
{
    WriteRegister(0x20, x0);
    WriteRegister(0x21, y0);       
}   

// example
void Display9225::FlashFrame()
{
    Pixel_t videoBuffer[WINDOW_WIDTH*WINDOW_HEIGHT];
    // Fill the entire buffer with RGB565 red
    for(size_t i = 0; i < (WINDOW_WIDTH * WINDOW_HEIGHT); i++)
    {
        videoBuffer[i] = colour_red;
    }

    // prepare DISPLAY for a stream:
    // (has to be done only once, or perhaps repeatedly 
    // when the SPI bus is thrown off by e.g. bus noise

    // 0/ Make sure PIO is in ready state
    WaitForPIO(); 
    
    // 1/ Set cursor to the origin (blocking)
    SetOrigin();

    // 2/ GRAM write command, to initiate the stream:
    WriteStream();

    // 3/ Push the frame through DMA
    WriteFrame(videoBuffer);

    // 4/ SendFrame is non-blocking,
    // we could exit at this point, the caller might Check_PIO_interrupt() itself,
    // then push next frame:
    // .. SendFrame() ..; 
    // .. and next ..

    // .. alternatively, block until WriteFrame() is done (PIO interrupt will trigger):
    WaitForPIO(); 
}

// end of class implementation


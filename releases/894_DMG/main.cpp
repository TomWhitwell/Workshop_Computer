// Peanut-GB emulator settings
#define ENABLE_LCD 1
#define ENABLE_SOUND 1
#define PEANUT_GB_HIGH_LCD_ACCURACY 1
#define PEANUT_GB_USE_BIOS 0
#define PEANUT_GB_12_COLOUR 0

#define USE_WALNUT 0

#include <cstddef>
#include "romsymbols.h"
#include "memory.h"
#include "fifocom.h"
#include "pico/multicore.h"
#include <cmath>
#include "pico/stdlib.h"
#include <stdio.h>
#include "display9225.h"
#include "pico/multicore.h"
#include "sound.h"
#include "video.h"
#if USE_WALNUT == 1
#include "walnut_gbc.h"
#else
#include "peanut_gb.h"
#endif
#include "sound_func.h"
#include "flash_support.h"
#include "pico/flash.h"
#include "usb_support.h"
#include "ComputerCard.h"
#include "menu.h"
#include "msc.h"
#include <pico/platform.h>

// Fix/investigate:
// - display on/off seems to throw display timing of in LSDJ?
// - re-enable interlacing
// - further investigate cpu_time accuracy
// - make trigger out more precise in time, investigate sync out

// Peanut structure and functions 
__scratch_y("peanut") alignas(4) struct gb_s gb; // put the structure in scratch ram for speed

/**
 * Returns a byte from the ROM file at the given address.
 */
uint8_t gb_rom_read(struct gb_s *gb, const uint_fast32_t addr)
{
	#if FASTROM0 == 1 // XIP seems to perform better than mapping to SRAM, so better set to 0
	(void) gb;
	if(addr < sizeof(rom_bank0))
		return rom_bank0[addr];
	#endif

	return rom[addr];
}

#if USE_WALNUT == 1
uint16_t gb_rom_read_16bit(struct gb_s *gb,const uint_fast32_t addr) {
      const uint8_t *src = &rom[addr];
      // Alignment check, not required for all platforms. ESP32 series mcu flash memory and psram sources *require* this
      if ((uintptr_t)src & 1) {
          // fallback to safe 8-bit reads when not aligned
          return ((uint16_t)src[0]) | ((uint16_t)src[1] << 8);          
      } 
      return *(uint16_t *)src;
}

uint32_t gb_rom_read_32bit(struct gb_s *gb, uint_fast32_t addr)
{
    const uint8_t *src = &rom[addr];

    // ESP32 series MCUs flash & PSRAM require 32-bit alignment for word loads
    if ((uintptr_t)src & 3) {
        // Safe fallback
        return  (uint32_t)src[0]
              | ((uint32_t)src[1] << 8)
              | ((uint32_t)src[2] << 16)
              | ((uint32_t)src[3] << 24);
    }

    // Aligned fast path
    return *(const uint32_t *)src;
}
#endif

/**
 * Returns a byte from the cartridge RAM at the given address.
 */
uint8_t gb_cart_ram_read(struct gb_s *gb, const uint_fast32_t addr)
{
	(void) gb;

	#if BIGRAM == 1
	return ram[addr];
	#else
	if (addr<sizeof(ram)){
		return ram[addr];
	}
	else
	{
		return xram[addr];
	}
	#endif
}

/**
 * Writes a given byte to the cartridge RAM at the given address.
 */
void gb_cart_ram_write(struct gb_s *gb, const uint_fast32_t addr,
		       const uint8_t val)
{
	if (addr<sizeof(ram)){
		ram[addr] = val;
	}
}

/**
 * Ignore all errors.
 */
void gb_error(struct gb_s *gb, const enum gb_error_e gb_err, const uint16_t addr)
{
#if 1
	const char* gb_err_str[4] = {
			"UNKNOWN",
			"INVALID OPCODE",
			"INVALID READ",
			"INVALID WRITE"
		};
	#if USB_SUPPORT == 0
	printf("Error %d occurred: %s at %04X\n.\n", gb_err, gb_err_str[gb_err], addr);
	#endif
//	abort();
#endif
}

// unused, stub
void lcd_draw_line(struct gb_s *gb, const uint8_t pixels[LCD_WIDTH], const uint_fast8_t line)
{
}

//===========================================================================================
// ComputerCard derived class

class SecondCore : public ComputerCard
{
	// Variables for communication between the two cores
	volatile int16_t out; // output from slow core to 48kHz core.
	
public:
	SecondCore()
	{}

	// Start the second core.
	void StartSecondCore()
	{
		instance = this;
		multicore_launch_core1(core1);
	}

	// Boilerplate to call member function as second core
	static void core1()
	{
		instance->SlowProcessingCore();
	}

	// UI startup dance
	void __in_flash() led_startup() {
		LedOn(0, true);
		sleep_ms(75);
		LedOn(0, false); LedOn(1, true);
		sleep_ms(75);
		LedOn(1, false); LedOn(3, true);
		sleep_ms(75);
		LedOn(3, false); LedOn(5, true);
		sleep_ms(75);
		LedOn(5, false); LedOn(4, true);
		sleep_ms(75);
		LedOn(4, false); LedOn(2, true);
		sleep_ms(75);
		LedOn(2, false); LedOn(0, true);
		sleep_ms(75);
		LedOn(0, false); 
	}

	// Code for second RP2040 core, blocking
	void SlowProcessingCore()
	{
		#if USB_SUPPORT == 0
		printf("second core started\n");
		#endif

		display.Initialise();

		enum gb_init_error_e ret;

		#if USE_WALNUT == 1
		ret = gb_init(&gb,&gb_rom_read,&gb_rom_read_16bit,&gb_rom_read_32bit,&gb_cart_ram_read,&gb_cart_ram_write,&gb_error,NULL);
		#else
		ret = gb_init(&gb, &gb_rom_read, &gb_cart_ram_read,&gb_cart_ram_write, &gb_error, NULL);
		#endif

		if (ret != GB_INIT_NO_ERROR) {
			#if USB_SUPPORT == 0
 		   	printf("gb_init failed: %d\n", (int)ret);
			#endif
    		while (1) {
        		tight_loop_contents();
    		}
		}

		#if USB_SUPPORT == 0
		printf("Firmware flash start: 0x%08lX\n",static_cast<unsigned long>(flash_start));
		printf("Firmware flash end:   0x%08lX\n",static_cast<unsigned long>(flash_end));
		printf("First free sector:    0x%08lX\n",static_cast<unsigned long>(first_free_sector));
		printf("WS flash size %d//%d\n",FlashSizeBytes(),PICO_FLASH_SIZE_BYTES);
		printf("Cartridge type: %02X\n", rom[0x147]);
		printf("ROM size code: %02X\n", rom[0x148]);
		printf("RAM size code: %02X\n", rom[0x149]); 
		printf("MBC: %u\n", gb.mbc);
		printf("Cart RAM: %u\n", gb.cart_ram);
		printf("RAM banks: %u\n", gb.num_ram_banks);
		printf("ROM banks: %u\n", gb.num_rom_banks_mask + 1);
		printf("ROM flash: %p\n", (const void*)rom,rom[32]);
		#endif

		//if (gb.num_ram_banks > 4) gb.num_ram_banks = 4; // dont claim more banks than RAM provided (Lsdj)

		// initialise peanutgb
		gb.wram = wram;
		gb.vram = vram;
		gb_init_lcd(&gb, lcd_draw_line);
		gb.direct.interlace = 0;
		
		// initialise counters for core CPU loop
		gb.counter.cpu_time = 0;
		gb.counter.frame_boundary = 70224;
		gb.gb_frame = 0;

		bool write_to_flash = false;

		// timers, output only if no USB host support compiled in
		#if USB_SUPPORT == 0
		uint32_t framecounter = 0;
		uint32_t start = time_us_32();
		uint32_t end = start;
		uint32_t substart = start;
		uint32_t sub = 0;
		uint32_t submax = UINT32_MAX;
		#endif

		display.SetOrigin();
		display.WriteStream();

		while (1)
		{
			// STEPPING CPU WAITING FOR A FRAME
			while(!gb.gb_frame)
			{
				__gb_step_cpu(&gb);				
			} 

			// peanutgb is far from cycle-exact
			// hack: we dont allow cpu_time to advance beyond the frame_boundary of 70224 cycles
			// the frame_boundary counter is hooked into peanut_gb.h 
			gb.counter.frame_boundary = gb.counter.cpu_time + 70224;
			gb.gb_frame = 0;

			// process switch and joypad inputs
			if (SwitchVal() != Switch::Down) {gb.direct.joypad = (uint8_t)buttons;} else { gb.direct.joypad = ~JOYPAD_START; }
			if (buttons == WRITE_FLASH_KEY_COMBO) write_to_flash = true;
			if (write_to_flash && buttons == 0xFFFF)
			{
				for (int i=0; i<6; i++) { LedOn(i,1); }
				save_ram_to_flash();
				for (int i=0; i<6; i++) { LedOn(i,0); }
				write_to_flash = false;
			}

			// debug info only if no USB support compiled in (so we can print to CDC)
			#if USB_SUPPORT == 0
			framecounter++;
			if (framecounter == 60)
			{
				end = time_us_32();
				if (sub<submax) { 
					submax = sub; 
					printf("[0x%08X] 60 frames: cycles %lu sub %lu (>%lu) d %lu latency %lu                \n",
						gb.counter.cpu_time,end-start,sub,submax,end-start-sub,gb.counter.cpu_time-audio_time);
				} else {
					printf("[0x%08X] 60 frames: cycles %lu sub %lu (>%lu) d %lu latency %lu                \r",
						gb.counter.cpu_time,end-start,sub,submax,end-start-sub,gb.counter.cpu_time-audio_time);
				}
				start = time_us_32();
				sub = 0;
				framecounter = 0;
			}
			substart = time_us_32(); // timer how much time spend waiting 
			#endif

			// Wait until the desired audio latency is restored:
			// hold core still if cpu has advanced more than LATENCY ticks beyond audio time
    		while ((uint32_t)(gb.counter.cpu_time - audio_time - LATENCY) < 0x80000000u)
			{
				tight_loop_contents();
			}
			#if USB_SUPPORT == 0
			sub += (time_us_32() - substart);
			#endif

			// attempt to reset cursor to origin, if PIO has time for this
			if (display.Check_PIO_interrupt()) { 
				display.SetOrigin();
				display.WriteStream();
			}
		}
	}

	// 48kHz audio processing function
	virtual void ProcessSample()
	{	
		// start of new block? 
		if (sampleCount == 0) {
			// read the metadata to advance audio_time
			audio_time = meta_buf[audio_readhead*META_BLOCK_SIZE];

			// read the metadata to process cv
			uint32_t cv = meta_buf[1+(audio_readhead*META_BLOCK_SIZE)];
			
			// unpack
			CVOut1Millivolts(int16_t(cv) >> 1);	 // implementation defined..
			CVOut2Millivolts(int32_t(cv) >> 17); // implementation defined..
			PulseOut1(cv & 1u);
			PulseOut2(cv & (1u<<16));
		}

		// audio DAC outputs
		AudioOut1(out_buf[((audio_readhead*AUDIO_BLOCK_SIZE)+sampleCount)<<1]>>4);
		AudioOut2(out_buf[(((audio_readhead*AUDIO_BLOCK_SIZE)+sampleCount)<<1)+1]>>4);

		// advance counters
		if (++sampleCount == AUDIO_BLOCK_SIZE) 
		{
			sampleCount = 0;
			if (++audio_readhead == QUEUESIZE) {
				audio_readhead = 0;
			}

			// detect audio underrun
			if (audio_readhead == audio_writehead)
			{
				underflow++;
				// move readhead backwards by BOUNCE_BACK blocks
				audio_readhead = (audio_readhead + QUEUESIZE - BOUNCE_BACK) & (QUEUESIZE-1);
			}
		}
	}

private:
	static SecondCore *instance;
};

// objects in the global space
SecondCore *SecondCore::instance = nullptr;
SecondCore sc;
Display9225 display;

//===========================================================================================
// MSC disk mode

#if USB_SUPPORT == 1 // if tinyusb enabled, compile in disk mode

Menu menu;

void Count(uint32_t value) {menu.Count(value);}

int __in_flash() disk_mode()
{
	tusb_rhport_init_t dev_init = {
        .role  = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL
    };

	msc_setup_disk();

    tusb_init(BOARD_TUD_RHPORT, &dev_init);

	while (true)
	{
		constexpr uint32_t dance_tempo = 400000;
		
		static uint32_t now = time_us_32();
		
		tud_task();

		// catch disk_state
		if (disk_state==DiskState::EJECT) msc_reboot();

		if (time_us_32()-now>dance_tempo) {
			if (msc_isdirty()) {
				menu.Dance(2);
			} else {
				menu.Dance(1);
			}
			now = time_us_32();	
		}
	}

}
#endif

//===========================================================================================
// emulator core0 loop
inline __attribute__((always_inline))
void ComputerCard::core0_loop() {

    // initialise some stuff... 

    static uint32_t data = 0;
	static uint16_t data16 = 0;
	
	static uint32_t sound_time  = 0;
	static uint32_t sound_ticks = sound_ticks_needed(AUDIO_BLOCK_SIZE);
	static int32_t  time = 0;
	
	static int16_t transpose1 = 0;
	static int16_t transpose2 = 0;
	
	static Switch switch_pos = Switch::Middle;
	static bool audio_mute = 0;

    // == core0 loop ==

    #if USB_SUPPORT == 1
        tuh_task();	
    #endif
    
    // store the DisplayState in order to loop certain functions at 60fps further down
    // note: fucntion exits immediately with DisplayState::FALSE if PIO still busy
    //DisplayState throttle60fps = display.RevolveFrame(); // Display_send_frame();	

    // check if core1 put something in the fifo
    if (fifo_peek(data)) {
        time = (int32_t)(data-sound_time); 	// if so, take out the time stamp, convert to relative time
        if (time <= (int32_t)sound_ticks)  	// check if time falls within the current audio block
        {
            fifo_consume(data16);			// if so, take out the data word and move the fifo head
            uint8_t addr = (data16 >> 8); 	
            uint8_t val  = data16;
            

            if (time < 0) { 
                #if USB_SUPPORT == 0 
                // Debug message only if no USB-support compiled in so CDC available..
                printf("warning: unprocessed event! audio time %d, time %d\n",audio_time,time);
                #endif 
                time = 0; 
            }

            if (addr == 0x25 && audio_mute) { 
                val = 0b01001000;	// replace by panning of ch3&4
            }

            audio_write_internal(time, addr|0xFF00, val); // todo: write directly to APU

            // if it is a trigger write, capture it
            if (addr == 0x14 && (val & 0x80)) {
                // Channel 1 trigger
                store_trigger |= (1u);
            }
            if (addr == 0x19 && (val & 0x80)) {
                // Channel 2 trigger
                store_trigger |= (1u<<16);
            }

        }
    }

    // check if emulator has advanced sufficiently so that a new audio block is ready
    uint32_t cpu_vs_blocktarget = (gb_cpu_time() - (sound_time + sound_ticks));
    if (cpu_vs_blocktarget < 0x80000000u) { 
    
        // we are going to produce a block, but...
        // we need the fifo to catch up to the current block 
        //  - either empty or time stamps beyound the block deadline
        if (check_fifo_empty() || time > sound_ticks) {
        
            // relative time equals sound_ticks
            // end audio frame
			constexpr bool stereo = true;
			apu.end_frame(sound_ticks);
            buf.end_frame(sound_ticks,stereo);

            // by the definition of SOUND_TICKS, samples available should be at least AUDIO_BLOCK
            int16_t* b = &out_buf[audio_writehead*AUDIO_BLOCK_SIZE*2];
            uint32_t* m = &meta_buf[audio_writehead*META_BLOCK_SIZE];
            *m = sound_time; // store sound_time at the beginning of the block

            buf.read_samples(b, AUDIO_BLOCK_SIZE*2);

            // adjust sound time to reflect a block has been created
            sound_time = sound_time + sound_ticks;

            // calculate the new sound ticks (block deadline) based on stereo samples needed minus still available
            sound_ticks = sound_ticks_needed(AUDIO_BLOCK_SIZE - (buf.samples_avail()>>1));

            // store the metadata and clear store_trigger
            *++m = store_trigger | (uint16_t)(transpose1 + freq_to_mv[osc1_freq()]) |  (uint32_t)(transpose2 + freq_to_mv[osc2_freq()]) << 16 ;
            store_trigger = 0; 

            // advance the write head
            audio_writehead++;
            if (audio_writehead == QUEUESIZE) audio_writehead = 0;
        }
    }
    
    // check for underflow
    static uint32_t underflow_previous = 0;
    if (underflow != underflow_previous) {
        #if USB_SUPPORT == 0  
        printf("\nunderflow, audiotime %d > soundtime %d writehead %d readhead %d\n",audio_time,sound_time,audio_writehead,audio_readhead);
        #endif
        
        underflow_previous = underflow;
        for (uint32_t i = 0; i < 6; i++)
        {
            LedOn(i, (underflow >> i) & 1);
        }

        // recovery is handled by the audio callback (moving audio time backwards)
    }
    
    // interface, update at approx at 1/50 hz
    if ( (audio_readhead & INTERFACE_MASK) == 0) {
        pitchshift = pitch_table[KnobVal(Knob::Main) >> 2];
        transpose1 = freq_transpose(KnobVal(Knob::X));
        transpose2 = freq_transpose(KnobVal(Knob::Y));
        
        // if switch is up, mute ch1 and ch2 and split ch3 and ch4 over L/R
        Switch sw = SwitchVal();
        if (sw != switch_pos) {
            if (sw == Switch::Middle) {
                audio_mute = false;
                audio_write_internal(time, 0xFF25, audio_read(0xFF25)); 
                switch_pos = sw;
				#if USB_SUPPORT == 0
                printf("unmute\n");
				#endif
            }	 
            if (sw == Switch::Up) {
                audio_mute = true;
                audio_write_internal(time, 0xFF25, 0b01001000); 
                switch_pos = sw;
				#if USB_SUPPORT == 0
                printf("mute\n");
				#endif
            }
        }

    }
}

//===========================================================================================
// main
int main()
{
	// increase clock speed
	set_sys_clock_khz(192000, true);

	#if USB_SUPPORT == 1
	
	// check if switch held, if so enter disk mode
	if (menu.DetectMode()) disk_mode();

	// if not continue
	tusb_rhport_init_t host_init = {
		.role = TUSB_ROLE_HOST,
		.speed = TUSB_SPEED_LOW
		};
	tusb_init(BOARD_TUH_RHPORT, &host_init);
	irq_set_priority(USBCTRL_IRQ, 128);
	
	#else
	
	stdio_init_all(); // for printf to serial
	
	#endif

	flash_safe_execute_core_init();

	init_audio();
	init_gb_freq_lut();
	init_memory();

	sc.StartSecondCore();

	sc.led_startup(); // waits 525ms, give emulator core a headstart

	sc.Run();
}
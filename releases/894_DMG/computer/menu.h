#pragma once
#include "ComputerCard.h"

// MIT license

class Menu : public ComputerCard
{
	int sampleCount = 0;
	bool cal = false;
	
	void __not_in_flash_func(ProcessSample)() override final
	{
		sampleCount++;
		// ComputerCard pre-loads the switch filter on the first few samples,
		// so a short wait (15 ms at 48 kHz) is enough for a settled reading
		if (sampleCount >= 720)
		{
			cal = (SwitchVal() == Switch::Down);
			Abort();
		}
	}

public:
	// Run() on core 0: fires ProcessSample() via DMA IRQ until Abort() exits it.
	bool DetectMode()
	{
		Run();
		return cal;
	}

	__in_flash() void SetLed(uint32_t index, bool onoff) {
        LedOn(index, onoff);
    }

	__in_flash() void Dance(uint32_t direction = 0)
	{
		static uint32_t dance_step = 0;
		LedOn(2*dance_step,0); LedOn(2*dance_step+1,0);
		dance_step += direction; 
		dance_step %= 3;
		LedOn(2*dance_step,1); LedOn(2*dance_step+1,1);
	}

	__in_flash() void Count(uint32_t value) {
		LedOn(0,(value  & 1u)); LedOn(1,(value  & 2u));
		LedOn(2,(value  & 4u)); LedOn(3,(value  & 8u));
		LedOn(4,(value & 16u)); LedOn(5,(value & 32u));
	}
};



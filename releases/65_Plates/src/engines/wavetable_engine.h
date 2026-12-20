#pragma once

#include <cstdint>

// Fixed-point Plaits Wavetable engine.
//
// Derived from DMDaudio/plaits-on-models (MIT) and Plaits/stmlib by
// Emilie Gillet (MIT). See THIRD_PARTY_NOTICES.md.

struct macro_wavetable
{
	uint32_t phase, f;
	int32_t pre[3]; // X Y Z (TIMBRE MORPH HARMONICS x 7), one-poled, Q24
	int32_t tgt[3];
	int32_t lp[3];
	int32_t prev, dlp;
};

class WavetableEngine
{
public:
	void Init();

	// inc: 32-bit phase increment at 48 kHz.
	// harm/timb/morph: 0..127, Plaits' raw knob range.
	// out/aux: Q15 samples.
	void Render(uint32_t inc,
	            uint8_t harm,
	            uint8_t timb,
	            uint8_t morph,
	            int32_t* out,
	            int32_t* aux,
	            int n);

private:
	macro_wavetable wt_ = {};
};

#pragma once

#include <cstdint>

// Fixed-point Plaits Virtual Analog engine (VA_VARIANT 2).
//
// Derived from the fixed-point port in DMDaudio/plaits-on-models (MIT) and
// Emilie Gillet's Plaits (MIT). See THIRD_PARTY_NOTICES.md.
//
// This is the Phase 0.2 engine. It is deliberately only the engine: the LPG,
// envelope, post gain/limiter, model switching and UI come later.

struct macro_vso
{
	uint32_t mph, sph;   // master, slave phase
	uint32_t mf, sf;     // frequencies being glided from
	int32_t pw31, ppw31; // pulse width, previous
	int32_t ws;          // waveshape, Q16
	int32_t next, high;  // Q28
};

struct macro_vsaw
{
	uint32_t ph, f;
	int32_t pw31, ppw31, ws, next, high;
};

struct macro_va
{
	macro_vso primary, auxiliary, sync;
	macro_vsaw saw;
	int32_t sq_gain, saw_gain; // auxiliary_amount_, xmod_amount_: Q24
};

class VaEngine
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
	            int n,
	            bool want_out,
	            bool want_aux);

	// MIDI note in Q16 (note 69 = 440 Hz) -> phase increment at 48 kHz.
	static uint32_t IncOfNote(int32_t note_q16);

private:
	macro_va va_ = {};
};

#pragma once

#include <cstdint>

// Minimal fixed-point low-pass gate for the Plates spike.
//
// This is not the full Plaits vactrol model. It is a 2-pole low-pass whose
// cutoff and gain follow a decaying envelope. It is enough to make the six
// engines playable with a trigger; the final card can replace it with the
// Plaits LPG port.
class Lpg
{
public:
	void Init()
	{
		env_ = 0;
		lp1_ = 0;
		lp2_ = 0;
	}

	void SetOpen(bool open) { open_ = open; }

	void SetDecayShift(int shift)
	{
		if (shift < 8) shift = 8;
		if (shift > 18) shift = 18;
		decay_shift_ = shift;
	}

	void Trigger() { env_ = 1 << 24; } // Q24 envelope

	// Q15 envelope for CV and the gate threshold.
	int32_t Env() const { return env_ >> 9; }

	int32_t Process(int32_t in)
	{
		if (open_)
		{
			return in;
		}

		// Q24 state: the decay shift can go to 18 without stalling at a
		// large Q15 floor. The final floor makes the envelope reach zero.
		env_ -= env_ >> decay_shift_;
		if (env_ < 256)
		{
			env_ = 0;
		}

		const int32_t env = env_ >> 9; // Q15
		// Cutoff follows the envelope: ~120 Hz closed to near-open at full.
		int32_t coef = 512 + env;
		if (coef > 30000)
		{
			coef = 30000;
		}

		lp1_ += ((in - lp1_) * coef) >> 15;
		lp2_ += ((lp1_ - lp2_) * coef) >> 15;
		return (lp2_ * env) >> 15;
	}

private:
	int32_t env_ = 0; // Q24
	int32_t lp1_ = 0;
	int32_t lp2_ = 0;
	int decay_shift_ = 14;
	bool open_ = true;
};

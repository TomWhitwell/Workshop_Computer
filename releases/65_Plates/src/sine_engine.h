#pragma once

#include <cmath>
#include <cstdint>

// Phase 0.1 test engine: a fixed-point stereo sine.
//
// This is deliberately not a Plaits engine. It exists to exercise the block
// render, the ring buffer, the audio path, the control path and the CPU
// instrumentation before any real DSP is ported in.
class SineEngine
{
public:
	static constexpr int kTableSize = 512;

	void Init()
	{
		static constexpr float kTwoPi = 6.28318530717958647692f;
		for (int i = 0; i < kTableSize; ++i)
		{
			table_[i] = static_cast<int16_t>(
				sinf(kTwoPi * static_cast<float>(i) / kTableSize) * 32767.0f);
		}
		phase_ = 0;
		SetParams(440000, 900, 600);
	}

	// freq_millihz: frequency in thousandths of a hertz (440000 = 440 Hz).
	// amp / aux_amp: 0..2047, matching the ComputerCard audio range.
	void SetParams(uint32_t freq_millihz, int32_t amp, int32_t aux_amp)
	{
		if (freq_millihz < 1) freq_millihz = 1;
		if (freq_millihz > 2000000) freq_millihz = 2000000;
		if (amp < 0) amp = 0;
		if (amp > 2047) amp = 2047;
		if (aux_amp < 0) aux_amp = 0;
		if (aux_amp > 2047) aux_amp = 2047;

		freq_millihz_ = freq_millihz;
		amp_ = amp;
		aux_amp_ = aux_amp;

		phase_inc_ = static_cast<uint32_t>(
			(static_cast<uint64_t>(freq_millihz_) << 32) /
			(48000ULL * 1000ULL));
	}

	void Render(int32_t* out, int32_t* aux, int n)
	{
		for (int i = 0; i < n; ++i)
		{
			const uint32_t index = phase_ >> (32 - 9); // 512-entry table
			const uint32_t aux_index =
				(phase_ + 0x40000000u) >> (32 - 9); // 90 degrees later

			out[i] = (static_cast<int32_t>(table_[index]) * amp_) >> 15;
			aux[i] = (static_cast<int32_t>(table_[aux_index]) * aux_amp_) >> 15;

			phase_ += phase_inc_;
		}
	}

private:
	int16_t table_[kTableSize] = {};
	uint32_t phase_ = 0;
	uint32_t phase_inc_ = 0;
	uint32_t freq_millihz_ = 440000;
	int32_t amp_ = 900;
	int32_t aux_amp_ = 600;
};

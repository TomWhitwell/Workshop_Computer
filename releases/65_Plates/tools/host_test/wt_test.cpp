// Host smoke test for the fixed-point Wavetable engine.

#include "engines/wavetable_engine.h"
#include "engines/va_engine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace
{

void WriteLE16(FILE* f, uint16_t v)
{
	const uint8_t b[2] = {static_cast<uint8_t>(v & 0xff),
	                      static_cast<uint8_t>(v >> 8)};
	fwrite(b, 1, 2, f);
}

void WriteLE32(FILE* f, uint32_t v)
{
	const uint8_t b[4] = {static_cast<uint8_t>(v & 0xff),
	                      static_cast<uint8_t>((v >> 8) & 0xff),
	                      static_cast<uint8_t>((v >> 16) & 0xff),
	                      static_cast<uint8_t>((v >> 24) & 0xff)};
	fwrite(b, 1, 4, f);
}

void WriteWavHeader(FILE* f, uint32_t frames, uint16_t channels,
                    uint32_t sample_rate)
{
	const uint16_t bits = 16;
	const uint32_t data_bytes = frames * channels * (bits / 8);
	fwrite("RIFF", 1, 4, f);
	WriteLE32(f, 36 + data_bytes);
	fwrite("WAVE", 1, 4, f);
	fwrite("fmt ", 1, 4, f);
	WriteLE32(f, 16);
	WriteLE16(f, 1);
	WriteLE16(f, channels);
	WriteLE32(f, sample_rate);
	WriteLE32(f, sample_rate * channels * (bits / 8));
	WriteLE16(f, channels * (bits / 8));
	WriteLE16(f, bits);
	fwrite("data", 1, 4, f);
	WriteLE32(f, data_bytes);
}

int16_t Clamp16(int32_t v)
{
	if (v < -32768) return -32768;
	if (v > 32767) return 32767;
	return static_cast<int16_t>(v);
}

} // namespace

int main()
{
	constexpr int kSampleRate = 48000;
	constexpr int kSeconds = 2;
	constexpr int kBlock = 24;
	constexpr int kFrames = kSampleRate * kSeconds;

	WavetableEngine wt;
	wt.Init();

	const uint32_t inc = VaEngine::IncOfNote(69 << 16); // A4

	std::vector<int16_t> pcm(static_cast<size_t>(kFrames) * 2);
	int32_t peak_out = 0;
	int32_t peak_aux = 0;
	int64_t sum_out = 0;
	int64_t sum_aux = 0;
	int crossings = 0;
	int32_t previous = 0;

	for (int pos = 0; pos < kFrames; pos += kBlock)
	{
		int32_t out[32] = {};
		int32_t aux[32] = {};
		wt.Render(inc, 64, 64, 64, out, aux, kBlock);

		const int n = (pos + kBlock <= kFrames) ? kBlock : (kFrames - pos);
		for (int i = 0; i < n; ++i)
		{
			// Plaits applies out_gain 0.6 to this engine before the
			// limiter. Apply it here so the test WAV does not clip.
			const int32_t o = (out[i] * 3) / 5;
			const int32_t a = (aux[i] * 3) / 5;
			pcm[static_cast<size_t>(2 * (pos + i))] = Clamp16(o);
			pcm[static_cast<size_t>(2 * (pos + i) + 1)] = Clamp16(a);

			sum_out += o;
			sum_aux += a;
			if (o > peak_out) peak_out = o;
			if (-o > peak_out) peak_out = -o;
			if (a > peak_aux) peak_aux = a;
			if (-a > peak_aux) peak_aux = -a;

			if ((previous < 0 && o >= 0) || (previous >= 0 && o < 0))
			{
				++crossings;
			}
			previous = o;
		}
	}

	FILE* f = fopen("wt_a4.wav", "wb");
	if (f)
	{
		WriteWavHeader(f, kFrames, 2, kSampleRate);
		fwrite(pcm.data(), sizeof(int16_t), pcm.size(), f);
		fclose(f);
	}

	printf("WT A4: peak_out=%d peak_aux=%d mean_out=%.1f mean_aux=%.1f "
	       "zero_cross=%.1f Hz\n",
	       peak_out, peak_aux, static_cast<double>(sum_out) / kFrames,
	       static_cast<double>(sum_aux) / kFrames,
	       (crossings / 2.0) / kSeconds);
	printf("wrote wt_a4.wav (stereo: OUT left, AUX right)\n");
	return 0;
}

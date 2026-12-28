// Host smoke test for the fixed-point VA engine.
//
// Build and run from the release folder:
//   g++ -std=c++17 -O2 -I src tools/host_test/va_test.cpp src/engines/va_engine.cpp -o build-host-va
//   ./build-host-va
//
// It writes va_a4.wav (stereo: OUT left, AUX right) and prints level,
// peak and zero-crossing checks. This is not an A/B against Plaits; it is a
// "did the port come out silent, clipped, or wildly out of tune?" check.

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
	WriteLE16(f, 1); // PCM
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

	VaEngine va;
	va.Init();

	const uint32_t inc = VaEngine::IncOfNote(69 << 16); // A4

	std::vector<int16_t> pcm(static_cast<size_t>(kFrames) * 2);
	int64_t sum_out = 0;
	int64_t sum_aux = 0;
	int32_t peak_out = 0;
	int32_t peak_aux = 0;
	int32_t min_out = 0;
	int32_t max_out = 0;
	int crossings = 0;
	int32_t previous = 0;

	for (int pos = 0; pos < kFrames; pos += kBlock)
	{
		int32_t out[32] = {};
		int32_t aux[32] = {};
		va.Render(inc, 64, 64, 64, out, aux, kBlock, true, true);

		const int n = (pos + kBlock <= kFrames) ? kBlock : (kFrames - pos);
		for (int i = 0; i < n; ++i)
		{
			const int32_t o = out[i];
			const int32_t a = aux[i];
			const int16_t so = Clamp16(o);
			const int16_t sa = Clamp16(a);
			pcm[static_cast<size_t>(2 * (pos + i))] = so;
			pcm[static_cast<size_t>(2 * (pos + i) + 1)] = sa;

			sum_out += o;
			sum_aux += a;
			if (o > peak_out) peak_out = o;
			if (-o > peak_out) peak_out = -o;
			if (a > peak_aux) peak_aux = a;
			if (-a > peak_aux) peak_aux = -a;
			if (o < min_out) min_out = o;
			if (o > max_out) max_out = o;

			if ((previous < 0 && o >= 0) || (previous >= 0 && o < 0))
			{
				++crossings;
			}
			previous = o;
		}
	}

	FILE* f = fopen("va_a4.wav", "wb");
	if (f)
	{
		WriteWavHeader(f, kFrames, 2, kSampleRate);
		fwrite(pcm.data(), sizeof(int16_t), pcm.size(), f);
		fclose(f);
	}

	const double rms_out =
		std::sqrt(static_cast<double>(sum_out) / (kFrames * 1.0)); // not true RMS
	const double dc_out = static_cast<double>(sum_out) / kFrames;
	const double dc_aux = static_cast<double>(sum_aux) / kFrames;
	const double zc_hz = (crossings / 2.0) / kSeconds;

	printf("VA A4: peak_out=%d peak_aux=%d min_out=%d max_out=%d\n",
	       peak_out, peak_aux, min_out, max_out);
	printf("VA A4: mean_out=%.1f mean_aux=%.1f zero_cross=%.1f Hz (sum_out=%lld)\n",
	       dc_out, dc_aux, zc_hz, static_cast<long long>(sum_out));
	printf("wrote va_a4.wav (stereo: OUT left, AUX right)\n");

	(void)rms_out;
	return 0;
}

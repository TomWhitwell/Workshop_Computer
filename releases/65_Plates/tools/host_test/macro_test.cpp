// Host smoke test for the vendored Chords/String/Modal engines.

#include "engines/macro_engine.h"
#include "engines/va_engine.h"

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

void Run(const char* name, int zone, const char* filename)
{
	constexpr int kSampleRate = 48000;
	constexpr int kSeconds = 2;
	constexpr int kBlock = 24;
	constexpr int kFrames = kSampleRate * kSeconds;

	MacroEngine engine;
	engine.Init();

	const uint32_t inc = VaEngine::IncOfNote(69 << 16); // A4

	std::vector<int16_t> pcm(kFrames);
	int32_t peak = 0;
	int64_t sum = 0;
	int32_t out[32] = {};

	for (int pos = 0; pos < kFrames; pos += kBlock)
	{
		engine.Render(zone, inc, 64, 64, 64, out, kBlock);
		const int n = (pos + kBlock <= kFrames) ? kBlock : (kFrames - pos);
		for (int i = 0; i < n; ++i)
		{
			const int32_t v = out[i];
			pcm[static_cast<size_t>(pos + i)] = Clamp16(v);
			sum += v;
			if (v > peak) peak = v;
			if (-v > peak) peak = -v;
		}
	}

	FILE* f = fopen(filename, "wb");
	if (f)
	{
		WriteWavHeader(f, kFrames, 1, kSampleRate);
		fwrite(pcm.data(), sizeof(int16_t), pcm.size(), f);
		fclose(f);
	}

	printf("%s A4: peak=%d mean=%.1f -> %s\n", name, peak,
	       static_cast<double>(sum) / kFrames, filename);
}

} // namespace

int main()
{
	// Plates v1 zone order: WSH, FM, SWARM, CHORD, WAVETABLE, VA.
	Run("wsh", 0, "macro_wsh.wav");
	Run("fm", 1, "macro_fm.wav");
	Run("swarm", 2, "macro_swarm.wav");
	Run("chords", 3, "macro_chords.wav");
	Run("wavetable", 4, "macro_wavetable.wav");
	Run("va", 5, "macro_va.wav");
	return 0;
}

// Verify that the stereo render's OUT/AUX match the mono render at mix 0/127.

#include "engines/macro_engine.h"
#include "engines/va_engine.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

int main()
{
	constexpr int kBlock = 24;
	constexpr int kBlocks = 2000; // 1 second
	constexpr int kZones = 6;     // WSH, FM, SWARM, CHORD, WAVETABLE, VA
	const uint32_t inc = VaEngine::IncOfNote(69 << 16);
	bool ok = true;

	for (int zone = 0; zone < kZones; ++zone)
	{
		MacroEngine mono_out;
		MacroEngine mono_aux;
		MacroEngine stereo;
		mono_out.Init();
		mono_aux.Init();
		stereo.Init();

		int mismatches_out = 0;
		int mismatches_aux = 0;
		int peak_out = 0;

		for (int b = 0; b < kBlocks; ++b)
		{
			int32_t out_mono[kBlock] = {};
			int32_t aux_mono[kBlock] = {};
			int32_t out_stereo[kBlock] = {};
			int32_t aux_stereo[kBlock] = {};

			mono_out.RenderMix(zone, inc, 64, 64, 64, 0, out_mono, kBlock);
			mono_aux.RenderMix(zone, inc, 64, 64, 64, 127, aux_mono, kBlock);
			stereo.RenderStereo(zone, inc, 64, 64, 64, out_stereo, aux_stereo,
			                    kBlock);

			for (int i = 0; i < kBlock; ++i)
			{
				if (out_mono[i] != out_stereo[i]) ++mismatches_out;
				if (aux_mono[i] != aux_stereo[i]) ++mismatches_aux;
				const int32_t p = out_stereo[i] < 0 ? -out_stereo[i]
				                                    : out_stereo[i];
				if (p > peak_out) peak_out = p;
			}
		}

		const bool zone_ok = mismatches_out == 0 && mismatches_aux == 0;
		ok = ok && zone_ok;
		printf("zone %d: OUT mismatches=%d AUX mismatches=%d peak=%d %s\n",
		       zone, mismatches_out, mismatches_aux, peak_out,
		       zone_ok ? "OK" : "FAIL");
	}

	return ok ? 0 : 1;
}

#include "engines/macro_engine.h"

extern "C"
{
#include "engines/macro.h"
}

struct MacroEngine::Impl
{
	macro_voice voice = {};
};

MacroEngine::~MacroEngine()
{
	delete impl_;
}

void MacroEngine::Init()
{
	if (!impl_)
	{
		impl_ = new Impl();
	}
	macro_init(&impl_->voice);
}

void MacroEngine::Render(int zone, uint32_t inc, uint8_t harm, uint8_t timb,
                         uint8_t morph, int32_t* out, int n)
{
	uint8_t p[7] = {
		static_cast<uint8_t>(zone << 3),
		harm,
		timb,
		morph,
		0, // OUT only for the benchmark
		0,
		0,
	};

	int16_t mono[32] = {};
	macro_render(&impl_->voice, p, inc, mono, n);
	for (int i = 0; i < n; ++i)
	{
		out[i] = mono[i];
	}
}

void MacroEngine::RenderStereo(int zone, uint32_t inc, uint8_t harm,
                               uint8_t timb, uint8_t morph, int32_t* out,
                               int32_t* aux, int n)
{
	uint8_t p[7] = {
		static_cast<uint8_t>(zone << 3),
		harm,
		timb,
		morph,
		0,
		0,
		0,
	};

	int16_t mono_out[32] = {};
	int16_t mono_aux[32] = {};
	macro_render_stereo(&impl_->voice, p, inc, mono_out, mono_aux, n);
	for (int i = 0; i < n; ++i)
	{
		out[i] = mono_out[i];
		aux[i] = mono_aux[i];
	}
}

void MacroEngine::RenderMix(int zone, uint32_t inc, uint8_t harm, uint8_t timb,
                            uint8_t morph, uint8_t mix, int32_t* out, int n)
{
	uint8_t p[7] = {
		static_cast<uint8_t>(zone << 3),
		harm,
		timb,
		morph,
		mix,
		0,
		0,
	};

	int16_t mono[32] = {};
	macro_render(&impl_->voice, p, inc, mono, n);
	for (int i = 0; i < n; ++i)
	{
		out[i] = mono[i];
	}
}

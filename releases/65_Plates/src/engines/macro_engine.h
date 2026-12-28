#pragma once

#include <cstdint>

// Thin C++ wrapper around the vendored DMDaudio fixed-point engine layer.
// The macro layer supplies the six Plates models with separate OUT/AUX outputs.
//
// The vendored macro.h defines structs with the same names as the standalone
// VA/Wavetable headers, so it is kept out of this header (PIMPL).
class MacroEngine
{
public:
	MacroEngine() = default;
	~MacroEngine();

	void Init();

	// zone follows the MACRO_SEL order in macro_port.c:
	// 0 WSH, 1 FM, 2 SWARM, 3 CHORD, 4 WAVETABLE, 5 VA.
	// Writes mono OUT into out; aux is not used.
	void Render(int zone,
	            uint32_t inc,
	            uint8_t harm,
	            uint8_t timb,
	            uint8_t morph,
	            int32_t* out,
	            int n);

	void RenderStereo(int zone,
	                  uint32_t inc,
	                  uint8_t harm,
	                  uint8_t timb,
	                  uint8_t morph,
	                  int32_t* out,
	                  int32_t* aux,
	                  int n);

	// mono render with an explicit AUX mix: 0 = OUT, 127 = AUX.
	void RenderMix(int zone,
	               uint32_t inc,
	               uint8_t harm,
	               uint8_t timb,
	               uint8_t morph,
	               uint8_t mix,
	               int32_t* out,
	               int n);

private:
	struct Impl;
	Impl* impl_ = nullptr;
};

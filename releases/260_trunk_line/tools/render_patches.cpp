// Host renderer for the six acceptance patches.
// Build: clang++ -std=c++17 -O2 -I. tools/render_patches.cpp trunk_engine.cpp -o build/render_patches
// Run from the release directory (creates renders/*.wav).
#include "trunk_engine.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

using namespace trunk;

struct Frame {
	int16_t l;
	int16_t r;
};

static void writeWav(const char* path, const std::vector<Frame>& frames)
{
	FILE *f = fopen(path, "wb");
	if (!f) { printf("cannot open %s\n", path); return; }
	uint32_t dataBytes = (uint32_t)(frames.size() * 4);
	uint8_t hdr[44] = {};
	memcpy(hdr, "RIFF", 4);
	uint32_t riffSize = 36 + dataBytes;
	memcpy(hdr + 4, &riffSize, 4);
	memcpy(hdr + 8, "WAVEfmt ", 8);
	uint32_t fmtSize = 16;
	memcpy(hdr + 16, &fmtSize, 4);
	uint16_t audioFmt = 1, channels = 2, bits = 16;
	uint32_t rate = kSampleRate, byteRate = kSampleRate * 4;
	uint16_t blockAlign = 4;
	memcpy(hdr + 20, &audioFmt, 2);
	memcpy(hdr + 22, &channels, 2);
	memcpy(hdr + 24, &rate, 4);
	memcpy(hdr + 28, &byteRate, 4);
	memcpy(hdr + 32, &blockAlign, 2);
	memcpy(hdr + 34, &bits, 2);
	memcpy(hdr + 36, "data", 4);
	memcpy(hdr + 40, &dataBytes, 4);
	fwrite(hdr, 1, 44, f);
	fwrite(frames.data(), 1, dataBytes, f);
	fclose(f);
	printf("%s: %zu frames (%.1f s)\n", path, frames.size(), frames.size() / (double)kSampleRate);
}

static int binCenter(int bin, int count) { return (bin * 4096 + 2048) / count; }

static int mainDigitVal(uint8_t d)
{
	static const uint8_t order[10] = {
		DIG_1, DIG_2, DIG_3, DIG_4, DIG_5,
		DIG_6, DIG_7, DIG_8, DIG_9, DIG_0
	};
	for (int i = 0; i < 10; i++)
		if (order[i] == d) return binCenter(i, 10);
	return 0;
}

static int outcomeVal(Outcome o)
{
	switch (o) {
		case OUT_BUSY: return 410;
		case OUT_NO_ANSWER: return 1024;
		case OUT_REORDER: return 1433;
		case OUT_ANSWER: return 2048;
		case OUT_SIT_NC: return 2867;
		case OUT_SIT_VC: return 3686;
		default: return 2048;
	}
}

static int16_t clamp16(double v)
{
	if (v > 2046.0) v = 2046.0;
	if (v < -2046.0) v = -2046.0;
	return (int16_t)(v >= 0 ? v + 0.5 : v - 0.5);
}

struct Rig {
	Engine e;
	Inputs in;
	Outputs out;
	uint8_t homeSwitch;
	Rig(uint8_t sw, int mainVal, int xVal, int yVal, bool kb = false)
		: homeSwitch(sw)
	{
		in.switchPos = sw;
		in.knobMain = (int16_t)mainVal;
		in.knobX = (int16_t)xVal;
		in.knobY = (int16_t)yVal;
		in.keyboardConnected = kb;
		e.processSample(in, out);
	}
	void step() { e.processSample(in, out); }
	void tapDial()
	{
		in.switchPos = 0; for (int i = 0; i < 4; i++) step();
		in.switchPos = homeSwitch; step();
	}
	void key(uint8_t u, uint8_t mods = 0)
	{
		e.pushKey(u, mods, true); step();
		e.pushKey(u, mods, false); step();
	}
};

// Patch 1: dial as clock. Pulse Out 1 triggers a synthetic percussion voice,
// Audio Out 2 gives the mechanical clicks.
static void renderDialClock()
{
	Rig g(1, mainDigitVal(DIG_4), 3276, 2048, true);
	const uint8_t seq[4] = { DIG_4, DIG_4, DIG_2, DIG_9 };
	std::vector<Frame> out;
	double percEnv = 0.0, percPhase = 0.0;
	bool prevP1 = false;
	int seqIdx = 0;
	int wait = 0;
	for (int n = 0; n < kSampleRate * 8; n++) {
		if (wait == 0 && seqIdx < 4) {
			g.in.knobMain = (int16_t)mainDigitVal(seq[seqIdx]);
			for (int k = 0; k < 4; k++) g.step();
			g.tapDial();
			seqIdx++;
			wait = 30000;
		} else {
			g.step();
			if (wait > 0) wait--;
		}
		if (g.out.pulse1 && !prevP1) {
			percEnv = 700.0;
			percPhase = 0.0;
		}
		prevP1 = g.out.pulse1;
		double perc = 0.0;
		if (percEnv > 0.5) {
			percPhase += 2.0 * M_PI * 95.0 / kSampleRate;
			perc = sin(percPhase) * percEnv;
			percEnv *= 0.9988;
		}
		double l = (double)g.out.audio1 + perc;
		double r = (double)g.out.audio2;
		out.push_back({ clamp16(l), clamp16(r) });
	}
	writeWav("renders/01_dial_as_clock.wav", out);
}

// Patch 2: dial as pitch. CV Out 1 drives a synthetic VCO while the digits dial.
static void renderDialPitch()
{
	Rig g(1, mainDigitVal(DIG_4), 400, 0, true);
	const uint8_t seq[4] = { DIG_4, DIG_4, DIG_2, DIG_9 };
	std::vector<Frame> out;
	double phase = 0.0, env = 0.0;
	int seqIdx = 0, wait = 0;
	for (int n = 0; n < kSampleRate * 8; n++) {
		if (wait == 0 && seqIdx < 4) {
			g.in.knobMain = (int16_t)mainDigitVal(seq[seqIdx]);
			for (int k = 0; k < 4; k++) g.step();
			g.tapDial();
			seqIdx++;
			wait = 45000;
		} else {
			g.step();
			if (wait > 0) wait--;
		}
		// CV Out 1 is MIDI note; convert to Hz in the test synth.
		double freq = 440.0 * pow(2.0, ((int)g.out.cv1Note - 69) / 12.0);
		phase += 2.0 * M_PI * freq / kSampleRate;
		// Gate the VCO with the card's CV Out 2 dialling envelope.
		bool gate = g.out.cv2Millivolts > 1500;
		env += gate ? 0.002 : -0.0007;
		if (env > 1.0) env = 1.0;
		if (env < 0.0) env = 0.0;
		double vco = sin(phase) * 500.0 * env;
		double l = vco + (double)g.out.audio1 * 0.35;
		double r = (double)g.out.audio2;
		out.push_back({ clamp16(l), clamp16(r) });
	}
	writeWav("renders/02_dial_as_pitch.wav", out);
}

// Patch 3: tone pair / line state as material.
static void renderLineStates()
{
	Rig g(2, outcomeVal(OUT_ANSWER), 0, 1500, true);
	// Lever Up starts the call: dial tone -> 8675309 -> ringback -> answer.
	std::vector<Frame> out;
	for (int n = 0; n < kSampleRate * 8; n++) {
		g.step();
		out.push_back({ g.out.audio1, g.out.audio2 });
	}
	writeWav("renders/03_line_states.wav", out);
}

// Patch 4: handset. A synthetic voice goes into Audio In 1 while answered.
static void renderHandset()
{
	Rig g(2, outcomeVal(OUT_ANSWER), 0, 3000, true);
	g.in.connected[0] = true; // handset cable patched into Audio In 1
	// Lever Up starts the call; X low (0.4 s cadence), answer opens ~4.5 s.
	for (int n = 0; n < kSampleRate * 5; n++) g.step();
	std::vector<Frame> out;
	for (int n = 0; n < kSampleRate * 4; n++) {
		double t = n / (double)kSampleRate;
		// Voice-ish sum: 180 Hz fundamental with harmonics and tremolo.
		double f = 180.0;
		double voice = 0.0;
		voice += 0.55 * sin(2.0 * M_PI * f * t);
		voice += 0.30 * sin(2.0 * M_PI * 2.0 * f * t);
		voice += 0.15 * sin(2.0 * M_PI * 3.0 * f * t);
		voice *= 0.7 + 0.3 * sin(2.0 * M_PI * 3.0 * t);
		g.in.audio1 = (int16_t)(voice * 1200.0);
		g.step();
		out.push_back({ g.out.audio1, g.out.audio2 });
	}
	writeWav("renders/04_handset.wav", out);
}

// Patch 5: SIT motif (NA SIT code, then the ITU loop).
static void renderSit()
{
	Rig g(1, mainDigitVal(DIG_1), 400, 0, true);
	std::vector<Frame> out;
	int n = 0;
	for (; n < kSampleRate * 2; n++) {
		if (n == 1000) g.key(0x3A, 0); // F1: 913.8 / 1370.6 / 1776.7
		g.step();
		out.push_back({ g.out.audio1, g.out.audio2 });
	}
	for (; n < kSampleRate * 4; n++) {
		if (n == kSampleRate * 2 + 1000) g.key(0x40, 0); // F7
		g.step();
		out.push_back({ g.out.audio1, g.out.audio2 });
	}
	for (; n < kSampleRate * 8; n++) {
		if (n == kSampleRate * 4 + 1000) g.key(0x42, 0); // F9 ITU loop
		if (n == kSampleRate * 7) g.key(0x29, 0); // Esc stops loop
		g.step();
		out.push_back({ g.out.audio1, g.out.audio2 });
	}
	writeWav("renders/05_sit_motif.wav", out);
}

// Patch 6: 2600 Hz whistle-off as an instrument, with guard tone and a simple
// feedback echo added in the renderer to stand in for a spring reverb/delay.
static void render2600()
{
	Rig g(1, mainDigitVal(DIG_1), 400, 0, true);
	g.key(0x0A, 0); // guard on
	std::vector<Frame> out;
	std::vector<int16_t> delay(14400, 0); // 300 ms
	int di = 0;
	for (int n = 0; n < kSampleRate * 9; n++) {
		if (n == 2000 || n == kSampleRate * 3 || n == kSampleRate * 6) {
			g.key(0x0B, 0); // 1 s 2600 Hz burst
		}
		g.step();
		int16_t d = delay[di];
		delay[di] = (int16_t)(g.out.audio2 + (d * 5) / 8);
		di = (di + 1) % (int)delay.size();
		double r = (double)g.out.audio2 + d * 0.6;
		out.push_back({ g.out.audio1, clamp16(r) });
	}
	writeWav("renders/06_2600_echo.wav", out);
}

int main()
{
	renderDialClock();
	renderDialPitch();
	renderLineStates();
	renderHandset();
	renderSit();
	render2600();
	return 0;
}

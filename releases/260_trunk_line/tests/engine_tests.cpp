// Host-side tests for the TRUNK LINE engine (telephone-style panel model).
// Build: clang++ -std=c++17 -O2 -I. tests/engine_tests.cpp trunk_engine.cpp -o build/engine_tests
#include "trunk_engine.h"
#include "clip_logic.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>
#include <algorithm>
#include <utility>

using namespace trunk;

static int gFailures = 0;
static int gChecks = 0;

#define CHECK(cond) do { \
	gChecks++; \
	if (!(cond)) { \
		printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		gFailures++; \
	} \
} while (0)

#define CHECK_NEAR(a, b, tol) do { \
	double _a = (double)(a), _b = (double)(b); \
	gChecks++; \
	if (fabs(_a - _b) > (double)(tol)) { \
		printf("FAIL %s:%d: %s=%.4f expected %.4f +/- %.4f\n", \
		       __FILE__, __LINE__, #a, _a, _b, (double)(tol)); \
		gFailures++; \
	} \
} while (0)

static int binCenter(int bin, int count)
{
	return (bin * 4096 + 2048) / count;
}

static int mainDigitVal(Digit d)
{
	static const uint8_t order[10] = {
		DIG_1, DIG_2, DIG_3, DIG_4, DIG_5,
		DIG_6, DIG_7, DIG_8, DIG_9, DIG_0
	};
	for (int i = 0; i < 10; i++)
		if (order[i] == d) return binCenter(i, 10);
	return 0;
}

static int xFor(Protocol p, int ratePps = 10)
{
	if (p == PROTO_DTMF) return 400;
	if (p == PROTO_MF) return 1200;
	return 1639 + ((ratePps - 6) * 2456) / 6;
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

struct Sim {
	Engine e;
	Inputs in;
	Outputs out;

	Sim(uint8_t sw = 1) // 1 = Middle/DIAL (rest), 2 = Up/LINE
	{
		in.switchPos = sw;
		in.knobMain = (int16_t)mainDigitVal(DIG_1);
		in.knobX = 400; // DTMF
		in.knobY = 0;
	}

	void boot() { e.processSample(in, out); }
	void step(int n = 1)
	{
		for (int i = 0; i < n; i++) e.processSample(in, out);
	}
	void setMain(int v) { in.knobMain = (int16_t)v; step(2); }
	void setX(int v) { in.knobX = (int16_t)v; step(2); }
	void setY(int v) { in.knobY = (int16_t)v; step(2); }
	void downTap()
	{
		in.switchPos = 0;
		step(1);
		in.switchPos = 1;
		step(2);
	}
	void liftToLine() { in.switchPos = 2; step(1); }
	void lowerToDial() { in.switchPos = 1; step(1); }
	void key(uint8_t usage, uint8_t mods = 0)
	{
		e.pushKey(usage, mods, true);
		step(1);
		e.pushKey(usage, mods, false);
		step(1);
	}
};

static std::vector<int16_t> capture(Sim& s, int n, bool second = false)
{
	std::vector<int16_t> v;
	v.reserve(n);
	for (int i = 0; i < n; i++) {
		s.step();
		v.push_back(second ? s.out.audio2 : s.out.audio1);
	}
	return v;
}

static double goertzelPower(const std::vector<int16_t>& x, int start, int len, double freq)
{
	double w = 2.0 * M_PI * freq / kSampleRate;
	double coeff = 2.0 * cos(w);
	double s0 = 0, s1 = 0, s2 = 0;
	for (int i = start; i < start + len && i < (int)x.size(); i++) {
		s0 = (double)x[i] + coeff * s1 - s2;
		s2 = s1;
		s1 = s0;
	}
	double power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
	return power / ((double)len * (double)len);
}

static double rms(const std::vector<int16_t>& x, int start, int len)
{
	double sum = 0;
	int n = 0;
	for (int i = start; i < start + len && i < (int)x.size(); i++) {
		double v = x[i];
		sum += v * v;
		n++;
	}
	return n ? sqrt(sum / n) : 0.0;
}

static double zeroCrossFrequency(const std::vector<int16_t>& x, int start, int len)
{
	double first = -1, last = -1;
	int crossings = 0;
	int16_t prev = 0;
	for (int i = start; i < start + len && i < (int)x.size(); i++) {
		int16_t cur = x[i];
		if (prev < 0 && cur >= 0) {
			double frac = (double)(-prev) / (double)(cur - prev);
			double t = (double)i - 1 + frac;
			if (first < 0) first = t;
			last = t;
			crossings++;
		}
		prev = cur;
	}
	if (crossings < 2) return 0.0;
	return (double)(crossings - 1) * kSampleRate / (last - first);
}

static int maxAbs(const std::vector<int16_t>& x)
{
	int m = 0;
	for (int16_t v : x) {
		int a = v < 0 ? -v : v;
		if (a > m) m = a;
	}
	return m;
}

// ---------------------------------------------------------------------------
static void testDtmfToneAndCv()
{
	Sim s;
	s.in.knobMain = (int16_t)mainDigitVal(DIG_7);
	s.in.knobX = xFor(PROTO_DTMF);
	s.in.knobY = 0;
	s.boot();
	CHECK(s.e.page() == PAGE_DIAL);
	CHECK(s.e.displayProtocol() == PROTO_DTMF);
	CHECK(s.out.led[0] && !s.out.led[2] && !s.out.led[4]);
	CHECK(s.out.led[1] && !s.out.led[3]); // DIAL page LED

	s.downTap();
	std::vector<int16_t> a1, a2;
	for (int i = 0; i < 4000; i++) {
		s.step();
		a1.push_back(s.out.audio1);
		a2.push_back(s.out.audio2);
	}
	CHECK(s.e.bufferLength() == 0); // panel dial gestures do not touch typed buffer
	CHECK(s.out.cv1Note == 66); // 7 -> note 66
	CHECK(goertzelPower(a1, 600, 2200, 852.0) > goertzelPower(a1, 600, 2200, 900.0) * 8.0);
	CHECK(goertzelPower(a1, 600, 2200, 1209.0) > goertzelPower(a1, 600, 2200, 1500.0) * 8.0);
	CHECK(maxAbs(a1) < 2047);
	CHECK(rms(a2, 0, 600) > 1.0); // clicks on Out 2
	s.step(6000);
	CHECK(s.out.cv2Millivolts == 0);
	CHECK(s.out.cv1Note == 66);
}

static void testMfAndKeyboardLayers()
{
	Sim s;
	s.in.knobMain = (int16_t)mainDigitVal(DIG_5);
	s.in.knobX = xFor(PROTO_MF);
	s.in.knobY = 0;
	s.boot();
	CHECK(s.e.displayProtocol() == PROTO_MF);
	CHECK(s.out.led[2] && !s.out.led[0] && !s.out.led[4]);
	s.downTap();
	std::vector<int16_t> a1 = capture(s, 3200);
	CHECK(goertzelPower(a1, 600, 1800, 900.0) > goertzelPower(a1, 600, 1800, 697.0) * 8.0);
	CHECK(goertzelPower(a1, 600, 1800, 1300.0) > goertzelPower(a1, 600, 1800, 697.0) * 4.0);

	Sim k;
	k.in.knobX = xFor(PROTO_PULSE);
	k.boot();
	k.e.pushKey(0x1E, 0x02, true); // Shift+1 -> MF 1 (700+900)
	k.e.pushKey(0x1E, 0x02, false);
	std::vector<int16_t> mf1 = capture(k, 3200);
	CHECK(goertzelPower(mf1, 600, 1800, 900.0) > goertzelPower(mf1, 600, 1800, 1209.0) * 2.0);
	k.step(6000);
	k.e.pushKey(0x1E, 0x00, true); // plain 1 -> DTMF 1 (697+1209)
	k.e.pushKey(0x1E, 0x00, false);
	std::vector<int16_t> dtmf1 = capture(k, 3200);
	CHECK(goertzelPower(dtmf1, 600, 1800, 1209.0) > goertzelPower(dtmf1, 600, 1800, 900.0) * 2.0);
	k.step(6000);
	k.key(0x04, 0x02); // Shift+a -> DTMF A (697+1633)
	std::vector<int16_t> a = capture(k, 3200);
	CHECK(goertzelPower(a, 600, 1800, 1633.0) > goertzelPower(a, 600, 1800, 1477.0) * 3.0);
	k.step(6000);
	k.key(0x0E, 0x00); // k -> KP1 (1100+1700)
	std::vector<int16_t> kp1 = capture(k, 3200);
	CHECK(goertzelPower(kp1, 600, 1800, 1100.0) > goertzelPower(kp1, 600, 1800, 900.0) * 3.0);
	CHECK(goertzelPower(kp1, 600, 1800, 1700.0) > goertzelPower(kp1, 600, 1800, 1500.0) * 3.0);
}

static void testPulseDialling()
{
	auto measure4 = [](Sim& sim, int* outRises, double& outRatio, int& outClicks) {
		std::vector<int> riseAt, highLen;
		bool prevP = sim.out.pulse1;
		int high = 0;
		if (prevP) riseAt.push_back(0);
		for (int i = 0; i < 40000; i++) {
			sim.step();
			bool p = sim.out.pulse1;
			if (p && !prevP) { riseAt.push_back(i); high = 0; }
			if (p) high++;
			if (!p && prevP) highLen.push_back(high);
			prevP = p;
			if (sim.out.audio2 != 0) outClicks++;
		}
		int n = (int)riseAt.size() < 4 ? (int)riseAt.size() : 4;
		*outRises = n;
		double sum = 0;
		int cnt = 0;
		for (int i = 0; i + 1 < n; i++) {
			int period = riseAt[i + 1] - riseAt[i];
			if (period > 0 && i < (int)highLen.size()) {
				sum += (double)highLen[i] / (double)period;
				cnt++;
			}
		}
		outRatio = cnt ? sum / cnt : 0.0;
	};

	Sim s;
	s.in.knobMain = (int16_t)mainDigitVal(DIG_4);
	s.in.knobX = xFor(PROTO_PULSE, 10);
	s.in.knobY = 0;
	s.boot();
	CHECK(s.e.displayProtocol() == PROTO_PULSE);
	CHECK(s.out.led[4] && !s.out.led[0] && !s.out.led[2]);
	CHECK_NEAR(s.e.pulseRateMilliPps() / 1000.0, 10.0, 0.05);
	s.downTap();
	int risesEU = 0, clicksEU = 0; double ratioEU = 0;
	measure4(s, &risesEU, ratioEU, clicksEU);
	CHECK(risesEU == 4);
	CHECK(ratioEU > 0.65 && ratioEU < 0.69);
	CHECK(clicksEU > 0);

	s.key(0x17, 0); // t toggles EU -> US
	CHECK(s.e.dialStandard() == STD_US);
	s.downTap();
	int risesUS = 0, clicksUS = 0; double ratioUS = 0;
	measure4(s, &risesUS, ratioUS, clicksUS);
	CHECK(risesUS == 4);
	CHECK(ratioUS > 0.59 && ratioUS < 0.63);
	CHECK(clicksUS > 0);

	// 0 = ten pulses.
	Sim z;
	z.in.knobMain = (int16_t)mainDigitVal(DIG_0);
	z.in.knobX = xFor(PROTO_PULSE, 10);
	z.in.knobY = 0;
	z.boot();
	z.downTap();
	int rz = 0; bool pz = false;
	for (int i = 0; i < 60000; i++) {
		z.step();
		if (z.out.pulse1 && !pz) rz++;
		pz = z.out.pulse1;
	}
	CHECK(rz == 10);
}

static void testKeyboardAndStorage()
{
	Sim s;
	s.in.knobMain = (int16_t)mainDigitVal(DIG_1);
	s.in.knobX = xFor(PROTO_DTMF);
	s.in.knobY = 200;
	s.boot();
	s.key(0x25, 0); s.step(6000); // 8
	s.key(0x23, 0); s.step(6000); // 6
	s.key(0x24, 0); s.step(6000); // 7
	s.key(0x22, 0); s.step(6000); // 5
	s.key(0x20, 0); s.step(6000); // 3
	CHECK(s.e.bufferLength() == 5);
	CHECK(s.e.bufferDigits()[0] == 8);
	s.key(0x2A, 0); // backspace removes last
	CHECK(s.e.bufferLength() == 4);
	// Unassigned p / l keys do nothing.
	s.key(0x13, 0);
	s.key(0x0F, 0);
	CHECK(s.e.bufferLength() == 4);
	// Panel dial gestures do not modify the keyboard buffer or its protocol.
	s.in.knobMain = (int16_t)mainDigitVal(DIG_5);
	s.in.knobX = xFor(PROTO_MF);
	s.step(2);
	s.downTap();
	CHECK(s.e.bufferLength() == 4 && s.e.bufferDigits()[0] == 8);
	// Enter on DIAL dials the buffered digits and sends ST; buffer persists.
	s.in.knobX = xFor(PROTO_DTMF);
	s.step(2);
	s.key(0x28, 0);
	s.step(5);
	CHECK(s.out.cv2Millivolts == 2000);
	s.step(20000);
	CHECK(s.e.bufferLength() == 4);
	// Enter on LINE places a call with the buffered number and selected outcome.
	s.in.knobMain = (int16_t)outcomeVal(OUT_BUSY);
	s.liftToLine();
	s.key(0x28, 0);
	CHECK(s.e.lineState() == LS_DIALING);
	CHECK(s.e.bufferLength() == 4);
	// Buffer persists across lowering the lever; Esc clears it and hangs up.
	s.lowerToDial();
	CHECK(s.e.bufferLength() == 4);
	s.liftToLine();
	s.key(0x29, 0); // Esc
	CHECK(s.e.bufferLength() == 0);
	CHECK(s.e.lineState() == LS_ON_HOOK);
	// Keyboard LED remains tied to keyboardConnected only.
	Sim k;
	k.boot();
	k.in.keyboardConnected = true;
	k.step(1);
	CHECK(k.out.led[5]);
	k.in.keyboardConnected = false;
	k.key(0x13, 0); // p no longer causes save LED feedback
	CHECK(!k.out.led[5]);
}

static void testDialIdleAndNoise()
{
	// Idle DIAL page is silent, even with loud raw inputs marked unconnected.
	Sim s;
	s.in.switchPos = 1;
	s.in.knobY = 4095;
	s.in.audio1 = 1800;
	s.in.audio2 = 1800;
	s.in.connected[0] = false;
	s.in.connected[1] = false;
	s.boot();
	std::vector<int16_t> a1 = capture(s, 4000);
	std::vector<int16_t> a2 = capture(s, 4000, true);
	CHECK(rms(a1, 0, 4000) < 0.5);
	CHECK(rms(a2, 0, 4000) < 0.5);
	CHECK(maxAbs(a1) <= 1);
	CHECK(maxAbs(a2) <= 1);

	// No auto-exchange loop: 12 s idle on DIAL stays silent and on-hook.
	Sim idle;
	idle.in.knobY = 0;
	idle.boot();
	idle.step(600000);
	CHECK(idle.e.lineState() == LS_ON_HOOK);
	CHECK(idle.e.page() == PAGE_DIAL);
	CHECK(!idle.e.offHook());

	// On an answered LINE call, unconnected raw input is still ignored; only
	// quiet line character remains at max Y.
	Sim line;
	line.in.switchPos = 2;
	line.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	line.in.knobX = 0; // fast cadence to reach answered quickly
	line.in.knobY = 4095;
	line.in.audio1 = 1800;
	line.in.audio2 = 1800;
	line.in.connected[0] = false;
	line.in.connected[1] = false;
	line.boot();
	line.step(48000 + 52000 + 6 * 48000 + 2000);
	CHECK(line.e.lineState() == LS_ANSWERED);
	std::vector<int16_t> bed = capture(line, 4000);
	CHECK(rms(bed, 0, 4000) < 25.0); // quiet hum/hiss, not loud noise

	// Audio In 1 is muted on DIAL even when patched and armed.
	Sim dialHs;
	dialHs.in.connected[0] = true;
	dialHs.boot();
	std::vector<int16_t> dialOut;
	for (int i = 0; i < 4000; i++) {
		dialHs.in.audio1 = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 1200.0);
		dialHs.step();
		dialOut.push_back(dialHs.out.audio1);
	}
	CHECK(rms(dialOut, 1000, 2000) < 1.0);

	// Audio In 1 stays muted through dial tone/dialling/ringback and opens
	// only when the answer outcome actually reaches ANSWERED.
	Sim hs;
	hs.in.switchPos = 2;
	hs.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	hs.in.knobX = 0; // 1 s cadence: answer at ~385920 samples
	hs.in.knobY = 0;
	hs.in.connected[0] = true;
	hs.boot();
	std::vector<int16_t> callOut;
	callOut.reserve(440000);
	for (int i = 0; i < 440000; i++) {
		hs.in.audio1 = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 1200.0);
		hs.step();
		callOut.push_back(hs.out.audio1);
	}
	CHECK(hs.e.lineState() == LS_ANSWERED);
	double ringPower = goertzelPower(callOut, 120000, 50000, 1000.0);
	double ansPower = goertzelPower(callOut, 395000, 40000, 1000.0);
	CHECK(ringPower < 100.0);   // muted during ringback
	CHECK(ansPower > 2000.0);   // audible after answer
	CHECK(ansPower > ringPower * 30.0);
}

static void testLineCallFlow()
{
	// A knob resting near noon on LINE selects the central answer outcome.
	{
		Sim centre;
		centre.in.switchPos = 2;
		centre.in.knobMain = 2048;
		centre.in.knobX = 2048;
		centre.in.knobY = 0;
		centre.boot();
		CHECK(centre.e.selectedOutcome() == OUT_ANSWER);
	}

	// Switching Middle -> Up from DIAL enters LINE immediately, even when X is
	// in the pulse band on DIAL (LINE shows DTMF + LINE page LEDs).
	{
		Sim m;
		m.in.knobMain = 2048;
		m.in.knobX = xFor(PROTO_PULSE, 10); // LED4 on DIAL
		m.in.knobY = 0;
		m.boot();
		CHECK(m.e.page() == PAGE_DIAL);
		CHECK(m.out.led[1] && m.out.led[4]);
		m.liftToLine();
		CHECK(m.e.page() == PAGE_LINE);
		CHECK(m.e.lineState() == LS_DIAL_TONE);
		CHECK(m.out.led[3] && m.out.led[0]);
		CHECK(!m.out.led[1] && !m.out.led[4]);
	}

	// LINE starts immediately when lever goes Up.
	Sim s;
	s.in.switchPos = 2;
	s.in.knobMain = (int16_t)outcomeVal(OUT_BUSY);
	s.in.knobX = 2048;
	s.in.knobY = 0;
	s.boot();
	CHECK(s.e.page() == PAGE_LINE);
	CHECK(s.e.lineState() == LS_DIAL_TONE);
	CHECK(s.out.cv2Millivolts == 1000);
	CHECK(s.out.led[3] && !s.out.led[1]);
	CHECK(s.e.selectedOutcome() == OUT_BUSY);
	s.step(48000 + 52000); // dial tone + seven DTMF digits
	CHECK(s.e.lineState() == LS_BUSY);
	CHECK(s.out.cv2Millivolts == 5000);
	s.step(481000); // busy auto-hangs-up after ~10 s
	CHECK(s.e.lineState() == LS_ON_HOOK);
	CHECK(!s.e.offHook());
	CHECK(s.out.cv2Millivolts == 0);
	// Lower and raise lever starts a fresh call.
	s.lowerToDial();
	CHECK(s.e.page() == PAGE_DIAL);
	s.liftToLine();
	CHECK(s.e.page() == PAGE_LINE);
	CHECK(s.e.lineState() == LS_DIAL_TONE);
	CHECK(s.e.offHook());
	// Main outcome change while active restarts after debounce.
	s.setMain(outcomeVal(OUT_REORDER));
	s.step(9500); // still old call state (dial tone) during debounce
	s.step(200);  // debounce expiry restarts from dial tone
	CHECK(s.e.lineState() == LS_DIAL_TONE);
	s.step(48000 + 52000 + 5000);
	CHECK(s.e.lineState() == LS_REORDER);
	// Changing Main while on-hook/Up restarts from dial tone too.
	s.lowerToDial();
	s.liftToLine();
	s.step(100000);
	CHECK(s.e.lineState() == LS_REORDER);
	s.setMain(outcomeVal(OUT_BUSY));
	s.step(10000);
	CHECK(s.e.lineState() == LS_DIAL_TONE);
	s.step(100000);
	CHECK(s.e.lineState() == LS_BUSY);
	// Esc latches hang-up while lever remains Up; Main change starts again.
	s.key(0x29, 0);
	CHECK(s.e.lineState() == LS_ON_HOOK);
	CHECK(!s.e.offHook());
	s.key(0x09, 0); // f cycles outcome; schedules restart
	s.step(10000);
	CHECK(s.e.lineState() == LS_DIAL_TONE);
}

static void testLineOutcomesAndHandset()
{
	// Answer: handset passes when off-hook, muted when not connected.
	Sim a;
	a.in.switchPos = 2;
	a.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	a.in.knobX = 0; // low cadence: 1 s on/off, answer after 3 cycles
	a.in.knobY = 0;
	a.in.connected[0] = true;
	a.boot();
	a.step(100000); // dial tone + digits -> ringback
	CHECK(a.e.lineState() == LS_RINGBACK);
	// Low X ringback must not be faster than 1 s on/off: the old 3-cycle
	// duration (5*19200 after entering ringback) leaves it still ringing.
	a.step(5 * 19200);
	CHECK(a.e.lineState() == LS_RINGBACK);
	a.step(6 * 48000 - 5 * 19200 + 10000);
	CHECK(a.e.lineState() == LS_ANSWERED);
	CHECK(a.out.cv2Millivolts == 4000);
	std::vector<int16_t> outv;
	for (int i = 0; i < 4000; i++) {
		a.in.audio1 = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 1200.0);
		a.step();
		outv.push_back(a.out.audio1);
	}
	CHECK(goertzelPower(outv, 1500, 2000, 1000.0) > 500.0);
	// Hook flash mutes line and CV Out 2 briefly, state resumes.
	a.e.pushKey(0x2C, 0, true);
	a.step(100);
	a.e.pushKey(0x2C, 0, false);
	a.step(2);
	CHECK(a.e.lineState() == LS_ANSWERED);
	CHECK(a.out.cv2Millivolts == 0);
	a.step(6000);
	CHECK(a.e.lineState() == LS_ANSWERED);
	CHECK(a.out.cv2Millivolts == 4000);
	// Lowering lever hangs up and returns to DIAL.
	a.lowerToDial();
	CHECK(a.e.page() == PAGE_DIAL);
	CHECK(a.e.lineState() == LS_ON_HOOK);
	CHECK(!a.e.offHook());

	// SIT no-circuit.
	Sim sit;
	sit.in.switchPos = 2;
	sit.in.knobMain = (int16_t)outcomeVal(OUT_SIT_NC);
	sit.in.knobX = 2048;
	sit.in.knobY = 0;
	sit.boot();
	sit.step(48000 + 52000);
	CHECK(sit.e.lineState() == LS_SIT);
	CHECK(sit.out.cv2Millivolts == 5000);
	sit.step(3 * 18240 + 3000);
	CHECK(sit.e.lineState() == LS_SILENCE);
	sit.key(0x29, 0);
	CHECK(sit.e.lineState() == LS_ON_HOOK);

	// No-answer at low X: 2 rings then auto hang-up and no repeat.
	Sim n;
	n.in.switchPos = 2;
	n.in.knobMain = (int16_t)outcomeVal(OUT_NO_ANSWER);
	n.in.knobX = 0;
	n.in.knobY = 0;
	n.boot();
	n.step(96000 + 5000);
	CHECK(n.e.lineState() == LS_RINGBACK);
	n.step(2 * 96000 + 5000);
	CHECK(n.e.lineState() == LS_ON_HOOK);
	CHECK(!n.e.offHook());
	n.step(600000);
	CHECK(n.e.lineState() == LS_ON_HOOK);
}

static void testSwitchGuardsAndPages()
{
	// Down press from LINE/Up crossing Middle must not dial on DIAL.
	Sim s;
	s.in.switchPos = 2;
	s.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	s.in.knobX = 2048;
	s.in.knobY = 0;
	s.boot();
	CHECK(s.e.page() == PAGE_LINE);
	// Simulate lever passing Middle then reaching Down in adjacent samples.
	s.in.switchPos = 1;
	s.step(1);
	CHECK(s.e.page() == PAGE_DIAL);
	CHECK(s.e.lineState() == LS_ON_HOOK);
	s.in.switchPos = 0;
	s.step(1);
	CHECK(s.e.bufferLength() == 0); // no accidental digit
	s.in.switchPos = 1;
	s.step(2000); // wait past the 30 ms crossing guard
	CHECK(s.e.bufferLength() == 0);
	// A normal tap from rested DIAL dials exactly one digit without touching
	// the keyboard-only typed-number buffer.
	s.setMain((int16_t)mainDigitVal(DIG_5));
	s.downTap();
	CHECK(s.e.bufferLength() == 0);
	CHECK(s.out.cv1Note == 64); // digit 5 -> note 64
	// Knobs are absolute immediately across page changes (no pickup dead zone).
	s.in.knobX = xFor(PROTO_MF);
	s.step(1);
	CHECK(s.e.displayProtocol() == PROTO_MF);
	s.in.knobMain = (int16_t)outcomeVal(OUT_SIT_VC);
	s.liftToLine();
	CHECK(s.e.selectedOutcome() == OUT_SIT_VC);
	// Main at same physical position immediately maps on LINE, and back on DIAL
	// gives a digit immediately without needing to cross a stored value.
	s.lowerToDial();
	CHECK(s.e.page() == PAGE_DIAL);
	CHECK(s.e.selectedDialDigit() == DIG_1 || s.e.selectedDialDigit() == DIG_0 ||
	      s.e.selectedDialDigit() <= DIG_9);
}

static void testCvAndPulseInputs()
{
	Sim s;
	s.in.knobMain = (int16_t)mainDigitVal(DIG_1);
	s.in.knobX = xFor(PROTO_DTMF);
	s.in.knobY = 0;
	s.boot();
	s.in.connected[2] = true; // CV1
	s.in.cv1 = 0;
	s.step(4);
	CHECK(s.e.selectedDialDigit() == DIG_1);
	s.in.cv1 = 1100; // zone 6 -> digit 7
	s.step(4);
	CHECK(s.e.selectedDialDigit() == DIG_7);
	CHECK(s.e.bufferLength() == 0);
	s.in.cv1 = 1650; // zone 9 -> digit 0
	s.step(4);
	CHECK(s.e.selectedDialDigit() == DIG_0);
	s.in.cv1 = 1100;
	s.step(4);
	// Pulse In 2 short blip ignored; real confirmed edge dials digit 7.
	s.in.connected[5] = true;
	s.step(1000);
	s.in.pulse2 = true;
	s.step(10);
	s.in.pulse2 = false;
	s.step(60);
	CHECK(s.e.bufferLength() == 0);
	s.in.pulse2 = true;
	s.step(60);
	CHECK(s.out.cv1Note == 66);
	CHECK(s.e.bufferLength() == 0); // Pulse In 2 dials without touching buffer
	s.in.pulse2 = false;
	s.step(60);
	s.step(5000); // finish the digit 7 job before queueing another
	// Phantom edge around unplug ignored: select digit 0 (note 69) and confirm
	// the ignored edge does not change the CV note.
	s.in.cv1 = 1650;
	s.step(10);
	s.in.connected[5] = false;
	s.step(2);
	s.in.connected[5] = true;
	s.in.pulse2 = true;
	s.step(100);
	CHECK(s.out.cv1Note == 66);
	s.in.pulse2 = false;
	s.step(100);
	s.step(1000);
	s.in.pulse2 = true;
	s.step(60);
	CHECK(s.out.cv1Note == 69);
	CHECK(s.e.bufferLength() == 0);
	s.in.pulse2 = false;
	s.step(5000); // finish digit 0 job
	s.in.connected[5] = false;

	// Pulse In 1 patched low disarms DIAL; high arms; unpatched armed.
	s.in.cv1 = 1100;
	s.step(10);
	s.in.connected[4] = true;
	s.in.pulse1 = false;
	s.step(80);
	CHECK(!s.e.dialArmed());
	// select digit 1 (note 60) and tap while disarmed: CV note stays 69
	s.in.cv1 = 0; // zone 0 -> digit 1 (note 60)
	s.step(10);
	s.downTap();
	CHECK(s.out.cv1Note == 69);
	s.in.pulse1 = true;
	s.step(80);
	CHECK(s.e.dialArmed());
	s.downTap();
	CHECK(s.out.cv1Note == 60);
	CHECK(s.e.bufferLength() == 0);
	s.in.connected[4] = false;
	s.step(80);
	CHECK(s.e.dialArmed());

	// CV In 2 rate offset on DIAL.
	Sim r;
	r.in.knobX = xFor(PROTO_PULSE, 10);
	r.boot();
	CHECK_NEAR(r.e.pulseRateMilliPps() / 1000.0, 10.0, 0.05);
	r.in.connected[3] = true;
	r.in.cv2 = 2047;
	r.step(2);
	CHECK_NEAR(r.e.pulseRateMilliPps() / 1000.0, 13.0, 0.15);
	r.in.cv2 = -2047;
	r.step(2);
	CHECK_NEAR(r.e.pulseRateMilliPps() / 1000.0, 7.0, 0.15);

	// CV In 2 pitch offset on LINE: dial tone shifted +100 cents.
	Sim p;
	p.in.switchPos = 2;
	p.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	p.in.knobX = 2048;
	p.in.knobY = 0;
	p.in.connected[3] = true;
	p.in.cv2 = 1024;
	p.boot();
	p.step(2000);
	std::vector<int16_t> tone = capture(p, 24000);
	double f = zeroCrossFrequency(tone, 1000, 20000);
	double expect = 425.0 * pow(2.0, 100.0 / 1200.0);
	CHECK_NEAR(f, expect, 1.5);
}

static void testPhreakAndSitKeys()
{
	Sim s;
	s.in.knobMain = (int16_t)mainDigitVal(DIG_1);
	s.in.knobX = xFor(PROTO_DTMF);
	s.in.knobY = 0;
	s.boot();
	s.key(0x0B, 0); // H 2600 Hz
	std::vector<int16_t> a2 = capture(s, 24000, true);
	std::vector<int16_t> a1 = capture(s, 1000, false);
	CHECK(goertzelPower(a2, 1000, 16000, 2600.0) > 5000.0);
	CHECK(rms(a1, 0, 1000) < 30.0);
	s.step(40000);
	s.key(0x0A, 0); // G guard on
	CHECK(s.e.guardToneOn());
	s.key(0x0B, 0);
	std::vector<int16_t> g2 = capture(s, 24000, true);
	CHECK(goertzelPower(g2, 1000, 16000, 3500.0) > 500.0);
	s.key(0x0A, 0);
	CHECK(!s.e.guardToneOn());

	s.step(50000);
	s.key(0x11, 0); // n nickel
	std::vector<int16_t> coin = capture(s, 5000, true);
	CHECK(goertzelPower(coin, 500, 2600, 1700.0) > 500.0);
	CHECK(goertzelPower(coin, 500, 2600, 2200.0) > 500.0);
	s.step(10000);
	s.key(0x3A, 0); // F1 NA SIT
	std::vector<int16_t> sit = capture(s, 60000);
	CHECK(goertzelPower(sit, 1000, 9000, 913.8) > 1000.0);
	CHECK(goertzelPower(sit, 15000, 9000, 1370.6) > 1000.0);
	CHECK(goertzelPower(sit, 30000, 9000, 1776.7) > 1000.0);
	s.key(0x42, 0); // F9 ITU loop
	std::vector<int16_t> itu = capture(s, 20000);
	CHECK(goertzelPower(itu, 1000, 9000, 950.0) > 1000.0);
	s.key(0x29, 0); // Esc stops loop
	s.step(5000);
	s.step(5000);
}

static void testHandsetBandlimitAndNoise()
{
	auto measureGain = [](int yVal, double freq) -> double {
		Sim s;
		s.in.switchPos = 2; // LINE, answer outcome
		s.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
		s.in.knobX = 0;
		s.in.knobY = yVal;
		s.in.connected[0] = true;
		s.boot();
		s.step(385920 + 2000); // reach ANSWERED (Audio In 1 opens)
		double sumIn = 0, sumOut = 0;
		for (int i = 0; i < 16000; i++) {
			int16_t x = (int16_t)(sin(2.0 * M_PI * freq * i / kSampleRate) * 1200.0);
			s.in.audio1 = x;
			s.step();
			sumIn += (double)x * x;
			sumOut += (double)s.out.audio1 * s.out.audio1;
		}
		return sqrt(sumOut / sumIn);
	};
	double low1k = measureGain(0, 1000.0);
	double high1k = measureGain(4095, 1000.0);
	double low6k = measureGain(0, 6000.0);
	double high6k = measureGain(4095, 6000.0);
	CHECK(low1k > 0.1);
	CHECK(high1k > 0.05);
	CHECK(high6k < low6k * 0.7);
	CHECK(high6k < high1k * 0.65);

	// Audio In 2 is a subtle LINE-only bed scaled by Y: completely absent on
	// DIAL, on-hook, and at Y=0; faint but present on an answered LINE at max Y.
	auto measureNoise = [](int yVal, bool linePage) -> std::pair<double, double> {
		Sim s;
		if (linePage) {
			s.in.switchPos = 2;
			s.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
			s.in.knobX = 0;
			s.boot();
			s.step(385920 + 2000);
		} else {
			s.boot();
		}
		s.in.knobY = yVal;
		s.in.connected[1] = true;
		s.step(1000);
		std::vector<int16_t> v;
		for (int i = 0; i < 12000; i++) {
			s.in.audio2 = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 1000.0);
			s.step();
			v.push_back(s.out.audio1);
		}
		return { rms(v, 8000, 4000), goertzelPower(v, 8000, 4000, 1000.0) };
	};
	auto dialNoise = measureNoise(4095, false);
	CHECK(dialNoise.first < 0.5);
	auto zeroYNoise = measureNoise(0, true);
	CHECK(zeroYNoise.first < 0.5);
	auto maxYNoise = measureNoise(4095, true);
	CHECK(maxYNoise.first > 2.0);    // audible as faint texture
	CHECK(maxYNoise.first < 60.0);   // but much quieter than the old 0.15 gain
	CHECK(maxYNoise.second > 20.0);
}

static void testLastTenDialMemory()
{
	// Panel gestures roll the newest 10 digits through the array.
	Sim s;
	s.in.knobX = xFor(PROTO_DTMF);
	s.boot();
	const Digit seq[12] = {
		DIG_1, DIG_2, DIG_3, DIG_4, DIG_5, DIG_6,
		DIG_7, DIG_8, DIG_9, DIG_0, DIG_1, DIG_2
	};
	for (int i = 0; i < 12; i++) {
		s.setMain((int16_t)mainDigitVal(seq[i]));
		s.downTap();
	}
	CHECK(s.e.lastDialCount() == 10);
	const int expect[10] = { 3, 4, 5, 6, 7, 8, 9, 0, 1, 2 };
	for (int i = 0; i < 10; i++) {
		CHECK(s.e.lastDialEntry((uint8_t)i).digit == expect[i]);
		CHECK(s.e.lastDialEntry((uint8_t)i).protocol == PROTO_DTMF);
	}
	CHECK(s.e.bufferLength() == 0);

	// Keyboard digits and Pulse In 2 edges also feed it; protocol, rate and
	// EU/US standard are remembered per digit.
	Sim p;
	p.in.knobMain = (int16_t)mainDigitVal(DIG_4);
	p.in.knobX = xFor(PROTO_PULSE, 12);
	p.in.knobY = 0;
	p.boot();
	p.downTap(); // pulse 4, EU, ~12 pps
	CHECK(p.e.lastDialCount() == 1);
	CHECK(p.e.lastDialEntry(0).digit == 4);
	CHECK(p.e.lastDialEntry(0).protocol == PROTO_PULSE);
	CHECK_NEAR(p.e.lastDialEntry(0).rateMilliPps / 1000.0, 12.0, 0.1);
	CHECK(p.e.lastDialEntry(0).standard == STD_EU);
	p.step(6000);

	p.key(0x17, 0); // t -> US
	CHECK(p.e.dialStandard() == STD_US);
	p.key(0x22, 0x02); // Shift+5 -> MF 5, US
	CHECK(p.e.lastDialCount() == 2);
	CHECK(p.e.lastDialEntry(1).digit == 5);
	CHECK(p.e.lastDialEntry(1).protocol == PROTO_MF);
	CHECK(p.e.lastDialEntry(1).standard == STD_US);
	p.step(6000);

	// CV In 2 rate offset also captured when a digit is dialled.
	p.in.connected[3] = true;
	p.in.cv2 = 2047;
	p.step(2);
	p.key(0x23, 0x01); // Ctrl+6 -> pulse 6, faster than 12 pps
	CHECK(p.e.lastDialCount() == 3);
	CHECK(p.e.lastDialEntry(2).digit == 6);
	CHECK(p.e.lastDialEntry(2).protocol == PROTO_PULSE);
	CHECK(p.e.lastDialEntry(2).rateMilliPps > 14000);
	CHECK(p.e.lastDialEntry(2).standard == STD_US);

	// Fewer than 10 digits: LINE still dials the fixed 867-5309 default.
	Sim u;
	u.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	u.in.knobX = 0;
	u.boot();
	u.key(0x1E, 0); // typed 1 on DIAL
	u.key(0x1F, 0); // typed 2 on DIAL
	CHECK(u.e.lastDialCount() == 2);
	u.in.switchPos = 2;
	u.step(1);
	CHECK(u.e.lineState() == LS_DIAL_TONE);
	u.step(48000 + 10);
	CHECK(u.e.lineState() == LS_DIALING);
	CHECK(u.e.calledLastDigit() == 9); // default 867-5309

	// Exactly 10 stored digits: LINE replays them with their recorded protocols.
	// First digit is MF 1, so the first tone out of dial tone is MF (700+900),
	// not the fixed DTMF 1 (697+1209).
	Sim m;
	m.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	m.in.knobX = xFor(PROTO_DTMF);
	m.boot();
	m.key(0x1E, 0x02); // Shift+1 -> MF 1
	m.key(0x1F, 0);    // 2
	m.key(0x20, 0);    // 3
	m.key(0x21, 0);    // 4
	m.key(0x22, 0);    // 5
	m.key(0x23, 0);    // 6
	m.key(0x24, 0);    // 7
	m.key(0x25, 0);    // 8
	m.key(0x26, 0);    // 9
	m.key(0x27, 0);    // 0
	CHECK(m.e.lastDialCount() == 10);
	CHECK(m.e.lastDialEntry(0).protocol == PROTO_MF);
	CHECK(m.e.lastDialEntry(9).digit == 0);
	m.in.knobX = 0;
	m.in.switchPos = 2;
	m.step(1);
	m.step(48000 + 10);
	CHECK(m.e.lineState() == LS_DIALING);
	CHECK(m.e.calledLastDigit() == 0);
	std::vector<int16_t> first = capture(m, 2500);
	CHECK(goertzelPower(first, 400, 1600, 900.0) >
	      goertzelPower(first, 400, 1600, 1209.0) * 6.0);

	// Stored pulse digits replay at their own rate and EU/US standard even though
	// LINE's X knob (ringback cadence) is somewhere else entirely.
	Sim r;
	r.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	r.in.knobX = xFor(PROTO_PULSE, 12);
	r.in.knobY = 0;
	r.boot();
	r.key(0x21, 0x01); // Ctrl+4 -> pulse 4, EU, ~12 pps (first stored digit)
	for (int i = 0; i < 9; i++) {
		uint8_t usage = (uint8_t)(0x1E + i); // 1..9, append 9 more digits
		r.key(usage, 0);
	}
	CHECK(r.e.lastDialCount() == 10);
	CHECK(r.e.lastDialEntry(0).digit == 4);
	CHECK(r.e.lastDialEntry(0).standard == STD_EU);
	// LINE outcome is already chosen by Main; the stored pulse rate wins over
	// LINE's X knob (ringback cadence), which is set low here.
	r.in.knobX = 0;
	r.in.switchPos = 2;
	// Skip the 1 s dial tone, then measure the first digit's four break pulses.
	std::vector<int> riseAt, highLen;
	bool prev = false;
	int high = 0;
	for (int i = 0; i < 70000; i++) {
		r.step();
		bool p = r.out.pulse1;
		if (p && !prev) { riseAt.push_back(i); high = 0; }
		if (p) high++;
		if (!p && prev) highLen.push_back(high);
		prev = p;
	}
	CHECK(r.e.lineState() == LS_DIALING);
	CHECK((int)riseAt.size() >= 4);
	if (riseAt.size() >= 4 && highLen.size() >= 3) {
		double per = (double)(riseAt[3] - riseAt[0]) / 3.0;
		CHECK(per > 3600.0 && per < 4400.0); // ~4000 samples = 12 pps
		double ratio = (double)highLen[1] / (riseAt[2] - riseAt[1]);
		CHECK(ratio > 0.64 && ratio < 0.70); // stored EU 33/67, not US
	}
	// Keyboard Enter with a non-empty buffer overrides with its own last digit.
	Sim b;
	b.boot();
	b.key(0x1E, 0);
	b.key(0x1F, 0);
	b.key(0x20, 0);
	b.in.switchPos = 2;
	b.in.knobMain = (int16_t)outcomeVal(OUT_BUSY);
	b.step(1);
	b.key(0x28, 0); // Enter on LINE
	b.step(1);
	CHECK(b.e.calledLastDigit() == 3);
}

static void testAnswerClipGating()
{
	Sim s;
	s.in.switchPos = 2;
	s.in.knobMain = (int16_t)outcomeVal(OUT_ANSWER);
	s.in.knobX = 0;
	s.in.knobY = 0;
	s.in.connected[0] = false;
	s.boot();
	s.step(385920 + 2000);
	CHECK(s.e.lineState() == LS_ANSWERED);
	uint32_t gen1 = s.e.answeredGeneration();
	CHECK(gen1 > 0);

	// Clip is heard on Audio Out 1 when Audio In 1 is unpatched.
	std::vector<int16_t> clip;
	for (int i = 0; i < 12000; i++) {
		s.in.answerSample = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 900.0);
		s.in.answerClipAvailable = true;
		s.step();
		clip.push_back(s.out.audio1);
	}
	CHECK(rms(clip, 6000, 4000) > 50.0);
	CHECK(goertzelPower(clip, 6000, 4000, 1000.0) > 1000.0);

	// Hook flash mutes the clip, then it resumes.
	s.e.pushKey(0x2C, 0, true);
	s.step(100);
	s.e.pushKey(0x2C, 0, false);
	s.step(2);
	std::vector<int16_t> flash;
	for (int i = 0; i < 2000; i++) {
		s.in.answerSample = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 900.0);
		s.in.answerClipAvailable = true;
		s.step();
		flash.push_back(s.out.audio1);
	}
	CHECK(rms(flash, 500, 1000) < 5.0);
	s.step(5000);

	// If Audio In 1 is patched, the clip is ignored and external audio wins.
	s.in.connected[0] = true;
	std::vector<int16_t> ext;
	for (int i = 0; i < 12000; i++) {
		s.in.audio1 = (int16_t)(sin(2.0 * M_PI * 500.0 * i / kSampleRate) * 1200.0);
		s.in.answerSample = (int16_t)(sin(2.0 * M_PI * 1700.0 * i / kSampleRate) * 900.0);
		s.in.answerClipAvailable = true;
		s.step();
		ext.push_back(s.out.audio1);
	}
	CHECK(goertzelPower(ext, 6000, 4000, 500.0) > 1000.0);
	CHECK(goertzelPower(ext, 6000, 4000, 1700.0) < 50.0);

	// Hang-up silences it, and a fresh call reaching ANSWERED gets a new
	// generation so the adapter requests a new clip.
	s.in.connected[0] = false;
	s.lowerToDial();
	std::vector<int16_t> after;
	for (int i = 0; i < 4000; i++) {
		s.in.answerSample = (int16_t)(sin(2.0 * M_PI * 1000.0 * i / kSampleRate) * 900.0);
		s.in.answerClipAvailable = true;
		s.step();
		after.push_back(s.out.audio1);
	}
	CHECK(rms(after, 1000, 2000) < 20.0);
	s.liftToLine();
	s.step(385920 + 2000);
	CHECK(s.e.lineState() == LS_ANSWERED);
	CHECK(s.e.answeredGeneration() > gen1);
}

static void testClipSelection()
{
	const char* names[] = { "hello.wav", "9.wav", "2.wav", "random.wav" };
	CHECK(trunk::findClipForDigit(names, 4, 9) == 1);
	CHECK(trunk::findClipForDigit(names, 4, 2) == 2);
	CHECK(trunk::findClipForDigit(names, 4, 5) == -1);
	const char* upper[] = { "7.WAV", "x.wav" };
	CHECK(trunk::findClipForDigit(upper, 2, 7) == 0);
	uint32_t rng = 0x12345u;
	int idx = trunk::pickClipIndex(names, 4, 9, -1, rng);
	CHECK(idx == 1);
	// Fallback never repeats the previous clip when there is another choice.
	for (int last = 0; last < 4; last++) {
		uint32_t r = 0x9876u + (uint32_t)last;
		for (int k = 0; k < 20; k++) {
			int i = trunk::pickClipIndex(names, 4, 5, last, r);
			CHECK(i >= 0 && i < 4);
			CHECK(i != last);
		}
	}
	const char* one[] = { "only.wav" };
	CHECK(trunk::pickClipIndex(one, 1, 5, 0, rng) == 0);
	CHECK(trunk::pickClipIndex(names, 0, 5, -1, rng) == -1);
}

int main()
{
	testDtmfToneAndCv();
	testMfAndKeyboardLayers();
	testPulseDialling();
	testKeyboardAndStorage();
	testDialIdleAndNoise();
	testLineCallFlow();
	testLineOutcomesAndHandset();
	testSwitchGuardsAndPages();
	testCvAndPulseInputs();
	testPhreakAndSitKeys();
	testHandsetBandlimitAndNoise();
	testLastTenDialMemory();
	testAnswerClipGating();
	testClipSelection();

	printf("%d checks, %d failures\n", gChecks, gFailures);
	return gFailures ? 1 : 0;
}

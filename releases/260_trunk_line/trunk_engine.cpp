/*
 * TRUNK LINE - portable telephone / phone-phreak engine.
 * Implementation is fixed-point per sample; only lookup tables are built with
 * float at startup. See trunk_engine.h for the public interface.
 */
#include "trunk_engine.h"

#include <math.h>
#include <string.h>

namespace trunk {

namespace {

// ---------------------------------------------------------------------------
// Shared lookup tables (2 KiB sine + 1.6 KiB pitch + 8 KiB soft limiter)
// ---------------------------------------------------------------------------
int16_t gSine[1024];
uint32_t gPitch[401];
int16_t gLimiter[4096];
bool gTablesReady = false;

inline int32_t clampInt(int32_t v, int32_t lo, int32_t hi)
{
	if (v < lo) return lo;
	if (v > hi) return hi;
	return v;
}

void ensureTables()
{
	if (gTablesReady) return;
	const float twoPi = 6.28318530718f;
	for (int i = 0; i < 1024; i++) {
		float v = sinf(twoPi * (float)i / 1024.0f) * 32767.0f;
		gSine[i] = (int16_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
	}
	for (int c = -200; c <= 200; c++) {
		float v = exp2f((float)c / 1200.0f) * 16777216.0f;
		gPitch[c + 200] = (uint32_t)(v + 0.5f);
	}
	for (int a = 0; a < 4096; a++) {
		float y;
		if (a <= 1500)
			y = (float)a;
		else
			y = 1500.0f + 547.0f * tanhf((float)(a - 1500) / 700.0f);
		int32_t iv = (int32_t)(y + 0.5f);
		if (iv > 2047) iv = 2047;
		gLimiter[a] = (int16_t)iv;
	}
	gTablesReady = true;
}

inline int32_t sineInterp(uint32_t phase)
{
	uint32_t idx = phase >> 22;                  // 0..1023
	int32_t frac = (int32_t)((phase >> 6) & 0xFFFFu);
	int32_t a = gSine[idx];
	int32_t b = gSine[(idx + 1u) & 1023u];
	return a + (((b - a) * frac) >> 16);
}

inline int16_t softLimit(int32_t x)
{
	bool neg = x < 0;
	int32_t a = neg ? -x : x;
	if (a > 4095) a = 4095;
	int16_t y = gLimiter[a];
	return (int16_t)(neg ? -y : y);
}

inline uint32_t freq10ToBaseInc(int32_t freq10)
{
	if (freq10 <= 0) return 0;
	// 2^32 / 480000 in Q24: avoids a slow 64-bit software division inside the
	// 48 kHz audio ISR (two divisions at a DTMF start could overrun the 20 us
	// budget on the Cortex-M0+ and upset ComputerCard's ADC mux scanning).
	constexpr uint64_t kPhasePerTenthHzQ24 = 150119987579ull;
	return (uint32_t)(((uint64_t)freq10 * kPhasePerTenthHzQ24) >> 24);
}

inline uint32_t applyPitchToInc(uint32_t baseInc, int32_t cents)
{
	cents = clampInt(cents, -200, 200);
	return (uint32_t)(((uint64_t)baseInc * gPitch[cents + 200]) >> 24);
}

inline int32_t clickLevelFromY(int16_t y)
{
	// 500..~1000 counts, line-age macro makes clicks slightly louder.
	int32_t v = 500 + (((int32_t)y * 500) >> 12);
	return v;
}

// DTMF pair, tenths of Hz.
void dtmfPair(uint8_t digit, int32_t& f1, int32_t& f2)
{
	switch (digit) {
		case DIG_1: f1 = 6970; f2 = 12090; break;
		case DIG_2: f1 = 6970; f2 = 13360; break;
		case DIG_3: f1 = 6970; f2 = 14770; break;
		case DIG_4: f1 = 7700; f2 = 12090; break;
		case DIG_5: f1 = 7700; f2 = 13360; break;
		case DIG_6: f1 = 7700; f2 = 14770; break;
		case DIG_7: f1 = 8520; f2 = 12090; break;
		case DIG_8: f1 = 8520; f2 = 13360; break;
		case DIG_9: f1 = 8520; f2 = 14770; break;
		case DIG_0: f1 = 9410; f2 = 13360; break;
		case DIG_A: f1 = 6970; f2 = 16330; break;
		case DIG_B: f1 = 7700; f2 = 16330; break;
		case DIG_C: f1 = 8520; f2 = 16330; break;
		case DIG_D: f1 = 9410; f2 = 16330; break;
		default:    f1 = 6970; f2 = 12090; break;
	}
}

// MF (blue box) pair, tenths of Hz.
void mfPair(uint8_t digit, int32_t& f1, int32_t& f2)
{
	switch (digit) {
		case DIG_1: f1 = 7000;  f2 = 9000;  break;
		case DIG_2: f1 = 7000;  f2 = 11000; break;
		case DIG_3: f1 = 9000;  f2 = 11000; break;
		case DIG_4: f1 = 7000;  f2 = 13000; break;
		case DIG_5: f1 = 9000;  f2 = 13000; break;
		case DIG_6: f1 = 11000; f2 = 13000; break;
		case DIG_7: f1 = 7000;  f2 = 15000; break;
		case DIG_8: f1 = 9000;  f2 = 15000; break;
		case DIG_9: f1 = 11000; f2 = 15000; break;
		case DIG_0: f1 = 13000; f2 = 15000; break;
		case DIG_KP1: f1 = 11000; f2 = 17000; break;
		case DIG_KP2: f1 = 13000; f2 = 17000; break;
		case DIG_ST:  f1 = 15000; f2 = 17000; break;
		default:    f1 = 7000;  f2 = 9000;  break;
	}
}

const uint8_t kFixedNumber[7] = { 8, 6, 7, 5, 3, 0, 9 };

} // namespace

// ---------------------------------------------------------------------------
// Engine lifecycle
// ---------------------------------------------------------------------------
Engine::Engine()
{
	ensureTables();
	// 80 Hz thump and 50 Hz hum phase increments.
	thumpInc_ = freq10ToBaseInc(800);
	humInc_ = freq10ToBaseInc(500);
	yVal_ = 2048;
}

// ---------------------------------------------------------------------------
// Key event producer/consumer
// ---------------------------------------------------------------------------
bool Engine::pushKey(uint8_t usage, uint8_t mods, bool pressed)
{
	uint8_t next = (uint8_t)((keyHead_ + 1u) & (kKeyQueueSize - 1));
	if (next == keyTail_) return false;
	keyQueue_[keyHead_].usage = usage;
	keyQueue_[keyHead_].mods = mods;
	keyQueue_[keyHead_].pressed = pressed ? 1 : 0;
	keyHead_ = next;
	return true;
}

// ---------------------------------------------------------------------------
// One-pole filters
// ---------------------------------------------------------------------------
int32_t Engine::OnePoleHP::process(int32_t x, int32_t alpha)
{
	// int32 is safe: |alpha| <= 32768, |yPrev + x - xPrev| < 8192.
	int32_t y = (alpha * (yPrev + x - xPrev)) >> 15;
	xPrev = x;
	yPrev = y;
	return y;
}

int32_t Engine::OnePoleLP::process(int32_t x, int32_t alpha)
{
	int32_t y = yPrev + ((alpha * (x - yPrev)) >> 15);
	yPrev = y;
	return y;
}

// ---------------------------------------------------------------------------
// Input conditioning / panel
// ---------------------------------------------------------------------------
void Engine::updatePulseFilters(const Inputs& in)
{
	p1Patched_ = in.connected[4];
	p2Patched_ = in.connected[5];

	bool raw1 = p1Patched_ ? in.pulse1 : false;
	bool raw2 = p2Patched_ ? in.pulse2 : false;

	if (p1Patched_ != prevP1Patched_) {
		p1Stable_ = 0;
		p1LastRaw_ = raw1;
		p1Filtered_ = false;
	}
	if (p2Patched_ != prevP2Patched_) {
		p2Stable_ = 0;
		p2LastRaw_ = raw2;
		p2Filtered_ = false;
		p2IgnoreTimer_ = 960; // 20 ms: ignore phantom edges around plug/unplug
	}
	prevP1Patched_ = p1Patched_;
	prevP2Patched_ = p2Patched_;
	if (p2IgnoreTimer_ > 0) p2IgnoreTimer_--;

	// Pulse In 1: 1 ms level confirmation.
	if (raw1 != p1LastRaw_) {
		p1LastRaw_ = raw1;
		p1Stable_ = 0;
	}
	if (p1Stable_ < 48) {
		p1Stable_++;
		if (p1Stable_ >= 48) {
			bool old = p1Filtered_;
			p1Filtered_ = raw1;
			if (old != p1Filtered_) pulse1Changed_ = true;
		}
	}

	// Pulse In 2: confirmed rising edge only.
	if (raw2 != p2LastRaw_) {
		p2LastRaw_ = raw2;
		p2Stable_ = 0;
	}
	if (p2Stable_ < 48) {
		p2Stable_++;
		if (p2Stable_ >= 48) {
			bool old = p2Filtered_;
			p2Filtered_ = raw2;
			if (!old && p2Filtered_ && p2IgnoreTimer_ == 0)
				pulse2EdgeConfirmed_ = true;
		}
	}
}

void Engine::updateInputsAndPanel(const Inputs& in)
{
	rawMain_ = clampInt(in.knobMain, 0, 4095);
	rawX_ = clampInt(in.knobX, 0, 4095);
	rawY_ = clampInt(in.knobY, 0, 4095);
	yVal_ = (int16_t)rawY_;

	if (page_ == PAGE_DIAL) {
		Protocol band = protocolFromX(rawX_);
		lastProtocol_ = band;
		displayProtocol_ = band;
	} else {
		displayProtocol_ = activeProtocol_;
		// Absolute Main outcome selector. Only react when the physical knob
		// actually moves, so keyboard 'f' can set a temporary outcome without
		// being overwritten on the next sample.
		if (rawMain_ != lastRawMainLine_) {
			lastRawMainLine_ = rawMain_;
			uint8_t bin = lineOutcomeBin(rawMain_);
			if (bin != lastMainLineBin_) {
				lastMainLineBin_ = bin;
				lineOutcome_ = (Outcome)bin;
				scheduleLineRestart();
			}
		}
	}

	// CV In 1: digit selection, 10 zones over 0..+5 V (1-9, 0), with hysteresis.
	cv1Connected_ = in.connected[2];
	if (cv1Connected_) {
		int32_t clamped = clampInt((int32_t)in.cv1, 0, 1705);
		int32_t z = (clamped * 10) / 1706;
		if (z > 9) z = 9;
		if (!cv1HaveZone_) {
			cv1Zone_ = z;
			cv1HaveZone_ = true;
		} else if (z != cv1Zone_) {
			bool accept = false;
			if (z > cv1Zone_) {
				int32_t b = (z * 1706) / 10;
				accept = clamped >= b + 12;
			} else {
				int32_t b = (cv1Zone_ * 1706) / 10;
				accept = clamped <= b - 12;
			}
			if (accept) cv1Zone_ = z;
		}
	} else {
		cv1HaveZone_ = false;
		cv1Zone_ = 0;
	}

	// CV In 2: pulse-rate offset on DIAL (pulse band only), global pitch shift
	// on LINE. Only connected jacks count; unpatched reads zero.
	cv2Connected_ = in.connected[3];
	lastCv2Raw_ = cv2Connected_ ? (int32_t)in.cv2 : 0;
	lastCv2Raw_ = clampInt(lastCv2Raw_, -2048, 2047);
	int32_t newPitch = 0;
	if (page_ == PAGE_LINE) {
		newPitch = (lastCv2Raw_ * 200) / 2048;
		newPitch = clampInt(newPitch, -200, 200);
	}
	if (newPitch != pitchCents_) {
		pitchCents_ = newPitch;
		refreshPitch();
	}
}

void Engine::onPageChange(Page oldPage, Page newPage)
{
	clearJobs();
	cancelSit();
	jobTone_.active = false;
	progTone_.active = false;
	flashTimer_ = 0;
	restartTimer_ = 0;

	if (oldPage == PAGE_LINE) {
		bool wasActive = (lineState_ != LS_ON_HOOK) || signallingBusy();
		lineState_ = LS_ON_HOOK;
		lineTimer_ = 0;
		lineSubTimer_ = 0;
		ringCycles_ = 0;
		lineCadenceOn_ = false;
		lineSitPending_ = false;
		prevDesiredHook_ = false;
		lineHungUp_ = false;
		if (wasActive) fireEvent(); // hang-up
	}

	if (newPage == PAGE_LINE) {
		lineState_ = LS_ON_HOOK;
		lineTimer_ = 0;
		lineSubTimer_ = 0;
		lineCadenceOn_ = false;
		ringCycles_ = 0;
		lineSitPending_ = false;
		lineHungUp_ = false;
		prevDesiredHook_ = false;
		lastRawMainLine_ = rawMain_;
		lastMainLineBin_ = lineOutcomeBin(rawMain_);
		lineOutcome_ = (Outcome)lastMainLineBin_;
		activeProtocol_ = PROTO_DTMF;
		displayProtocol_ = activeProtocol_;
		// Hook edge is handled later in this sample; unpatched Up starts a call.
	} else {
		lineHungUp_ = false;
		prevDesiredHook_ = false;
		displayProtocol_ = protocolFromX(rawX_);
		lastProtocol_ = protocolFromX(rawX_);
	}
}

void Engine::handleSwitch(const Inputs& in)
{
	uint8_t sw = in.switchPos;
	if (sw == prevSwitch_) return;

	if (sw == 0) { // Down momentary: dial selected digit on DIAL only
		downActive_ = true;
		if (sitLoop_) cancelSit();
		// Only trust a press that began from a rested DIAL page. A press
		// reached while crossing down from LINE passes through Middle and is
		// ignored so it can never dial accidentally.
		if (page_ == PAGE_DIAL && lastStablePage_ == PAGE_DIAL && pageChangedTimer_ == 0) {
			if (armedNow()) performDialSelected();
		}
		prevSwitch_ = sw;
		return;
	}

	downActive_ = false;
	Page newPage = (sw == 2) ? PAGE_LINE : PAGE_DIAL;
	if (newPage != lastStablePage_) {
		Page old = lastStablePage_;
		lastStablePage_ = newPage;
		page_ = newPage;
		pageChangedTimer_ = 1440; // 30 ms guard against crossing transients
		onPageChange(old, newPage);
	} else {
		page_ = newPage;
	}
	prevSwitch_ = sw;
}

// ---------------------------------------------------------------------------
// Typed-number buffer / keyboard
// ---------------------------------------------------------------------------
void Engine::appendBuffer(uint8_t d)
{
	if (d > 9) return;
	if (bufferLen_ < kBufferMax)
		buffer_[bufferLen_++] = d;
}

void Engine::cycleOutcome()
{
	if (page_ != PAGE_LINE) return;
	lineOutcome_ = (Outcome)(((uint8_t)lineOutcome_ + 1) % OUT_COUNT);
	lastMainLineBin_ = (uint8_t)lineOutcome_;
	lastRawMainLine_ = rawMain_;
	scheduleLineRestart();
}

void Engine::refreshActiveOscPitch(TonePair& t)
{
	for (int i = 0; i < 2; i++) {
		Osc& o = t.osc[i];
		if (o.freq10 > 0)
			o.inc = applyPitchToInc(o.baseInc, pitchCents_);
	}
}

void Engine::refreshPitch()
{
	refreshActiveOscPitch(jobTone_);
	refreshActiveOscPitch(progTone_);
	refreshActiveOscPitch(sitTone_);
	refreshActiveOscPitch(phreakTone_);
}

void Engine::handleKeyPress(uint8_t usage, uint8_t mods)
{
	bool shift = (mods & 0x22) != 0; // left/right shift
	bool ctrl = (mods & 0x11) != 0;  // left/right ctrl

	// Digits 1..9, 0 (HID 0x1E..0x27)
	if (usage >= 0x1E && usage <= 0x27) {
		uint8_t d = (usage == 0x27) ? 0 : (uint8_t)(usage - 0x1E + 1);
		Protocol proto = PROTO_DTMF;
		if (ctrl) proto = PROTO_PULSE;
		else if (shift) proto = PROTO_MF;
		appendBuffer(d);
		entryProtocol_ = proto;
		dialDigitNow(proto, d);
		return;
	}

	// F1..F8 NA SIT codes, F9 ITU loop
	if (usage >= 0x3A && usage <= 0x42) {
		static const SitCode sitCodes[8] = {
			{ { 9138, 13706, 17767 }, { 13152, 13152, 18240 } }, // F1
			{ { 9138, 13706, 17767 }, { 18240, 18240, 18240 } }, // F2
			{ { 9138, 14285, 17767 }, { 13152, 13152, 18240 } }, // F3
			{ { 9138, 14285, 17767 }, { 18240, 18240, 18240 } }, // F4
			{ { 9852, 13706, 17767 }, { 13152, 13152, 18240 } }, // F5
			{ { 9852, 13706, 17767 }, { 18240, 18240, 18240 } }, // F6
			{ { 9852, 14285, 17767 }, { 13152, 13152, 18240 } }, // F7
			{ { 9852, 14285, 17767 }, { 18240, 18240, 18240 } }, // F8
		};
		if (usage <= 0x41) {
			triggerSit(&sitCodes[usage - 0x3A], false);
		} else {
			static const SitCode itu = {
				{ 9500, 14000, 18000 }, { 15840, 15840, 15840 }
			};
			triggerSit(&itu, true);
		}
		return;
	}

	switch (usage) {
		case 0x28: // Enter: send ST and place call / dial buffer
			placeBufferCall(page_ == PAGE_LINE);
			return;

		case 0x29: // Esc: hang up, clear buffer
			bufferLen_ = 0;
			cancelSit();
			if (page_ == PAGE_LINE) {
				doHangUp(true);
			} else {
				clearJobs();
				jobTone_.active = false;
			}
			return;

		case 0x2A: // Backspace
			if (bufferLen_ > 0) bufferLen_--;
			return;

		case 0x04: case 0x05: case 0x06: case 0x07: // A B C D
			if (usage == 0x07 && !shift) { // plain d = red box dime
				triggerCoin(1);
				return;
			}
			if (shift && !ctrl) { // Shift+A..D = DTMF fourth column
				uint8_t dig = (uint8_t)(DIG_A + (usage - 0x04));
				dialDigitNow(PROTO_DTMF, dig);
			}
			return;

		case 0x0A: // G: guard tone toggle
			if (!ctrl && !shift) {
				guardOn_ = !guardOn_;
				if (phreakMode_ == PH_2600 && phreakTone_.active) {
					phreakTone_.osc[1].on = guardOn_;
					phreakTone_.amp[1] = guardOn_ ? 350 : 0;
				}
			}
			return;

		case 0x0B: // H: 2600 Hz burst
			if (!ctrl && !shift) trigger2600();
			return;

		case 0x0E: // K: KP1 / Shift+K: KP2
			dialDigitNow(PROTO_MF, shift ? DIG_KP2 : DIG_KP1);
			return;

		case 0x11: // N: red box nickel
			if (!ctrl && !shift) triggerCoin(0);
			return;

		case 0x14: // Q: red box quarter
			if (!ctrl && !shift) triggerCoin(2);
			return;

		case 0x16: // S: ST
			dialDigitNow(PROTO_MF, DIG_ST);
			return;

		case 0x17: // T: toggle EU/US standard
			if (!ctrl && !shift)
				standard_ = (standard_ == STD_EU) ? STD_US : STD_EU;
			return;

		case 0x09: // F: cycle LINE outcome
			if (!ctrl && !shift) cycleOutcome();
			return;

		default: // includes unassigned p / l keys
			return;
	}
}

void Engine::handleSpaceRelease()
{
	if (!spaceDown_) return;
	uint64_t dur = sampleCounter_ - spaceDownSample_;
	spaceDown_ = false;
	if (dur >= 14400ull) { // 300 ms hold: DIAL arm toggle only
		if (page_ == PAGE_DIAL && !p1Patched_)
			dialArmed_ = !dialArmed_;
	} else {
		if (page_ == PAGE_LINE && offHookEffective_ && lineState_ != LS_ON_HOOK)
			startFlash();
	}
}

void Engine::handleKey(const KeyMsg& msg)
{
	if (msg.usage == 0x2C) { // Space
		if (msg.pressed) {
			if (sitLoop_) cancelSit();
			if (!spaceDown_) {
				spaceDown_ = true;
				spaceDownSample_ = sampleCounter_;
			}
		} else {
			handleSpaceRelease();
		}
		return;
	}
	if (!msg.pressed) return;
	if (sitLoop_) cancelSit();
	handleKeyPress(msg.usage, msg.mods);
}

// ---------------------------------------------------------------------------
// Dialling / line control
// ---------------------------------------------------------------------------
Protocol Engine::protocolFromX(int32_t x) const
{
	if (x < 820) return PROTO_DTMF;
	if (x < 1639) return PROTO_MF;
	return PROTO_PULSE;
}

int32_t Engine::xPulseRateMilli(int32_t x) const
{
	int32_t dx = clampInt(x - 1639, 0, 2456);
	return 6000 + (dx * 6000) / 2456;
}

int32_t Engine::currentDialRateMilliPps() const
{
	int32_t base = xPulseRateMilli(rawX_);
	int32_t off = 0;
	if (page_ == PAGE_DIAL && cv2Connected_)
		off = (lastCv2Raw_ * 3000) / 2048;
	return clampInt(base + off, 3000, 15000);
}

int32_t Engine::pulseRateMilliPps() const
{
	return currentDialRateMilliPps();
}

int32_t Engine::ringOnSamples(int32_t x) const
{
	// 1 s on/off at fully CCW to 2 s on/off at fully CW. Never faster than 1 s,
	// so the low X positions used for DTMF/MF on DIAL cannot turn ringback into
	// something that resembles the 0.5 s busy/reorder cadences.
	int32_t v = clampInt(x, 0, 4095);
	return 48000 + ((96000 - 48000) * v) / 4095;
}

int32_t Engine::patienceRings(int32_t x) const
{
	int32_t v = clampInt(x, 0, 4095);
	if (v <= 2048)
		return 2 + ((v * 2 + 1024) / 2048);
	return 4 + (((v - 2048) * 4 + 1024) / 2047);
}

bool Engine::armedNow() const
{
	return p1Patched_ ? p1Filtered_ : dialArmed_;
}

Digit Engine::selectedDialDigit() const
{
	if (cv1Connected_ && cv1HaveZone_)
		return cvZoneToDigit((uint8_t)cv1Zone_);
	return dialBinToDigit(mainDialBin(rawMain_));
}

uint8_t Engine::mainDialBin(int32_t v)
{
	int32_t b = (v * 10) >> 12;
	return (uint8_t)clampInt(b, 0, 9);
}

uint8_t Engine::lineOutcomeBin(int32_t v)
{
	// Wide central ANSWER zone (40-60%) so a knob resting near noon always
	// starts a normal answered call rather than landing on a failure tone.
	if (v < 820) return OUT_BUSY;        // 0-20%
	if (v < 1229) return OUT_NO_ANSWER;  // 20-30%
	if (v < 1638) return OUT_REORDER;    // 30-40%
	if (v < 2458) return OUT_ANSWER;     // 40-60%
	if (v < 3277) return OUT_SIT_NC;     // 60-80%
	return OUT_SIT_VC;                   // 80-100%
}

Digit Engine::dialBinToDigit(uint8_t bin)
{
	static const uint8_t table[10] = {
		DIG_1, DIG_2, DIG_3, DIG_4, DIG_5,
		DIG_6, DIG_7, DIG_8, DIG_9, DIG_0
	};
	return (Digit)table[bin % 10];
}

Digit Engine::cvZoneToDigit(uint8_t zone)
{
	static const uint8_t table[10] = {
		DIG_1, DIG_2, DIG_3, DIG_4, DIG_5,
		DIG_6, DIG_7, DIG_8, DIG_9, DIG_0
	};
	return (Digit)table[zone % 10];
}

uint8_t Engine::noteForDigit(uint8_t digit)
{
	if (digit >= DIG_1 && digit <= DIG_9)
		return (uint8_t)(59 + digit); // 1->60 ... 9->68
	switch (digit) {
		case DIG_0: return 69;
		case DIG_KP1: return 70;
		case DIG_KP2: return 71;
		case DIG_ST: return 72;
		case DIG_A: return 73;
		case DIG_B: return 74;
		case DIG_C: return 75;
		case DIG_D: return 76;
		default: return 60;
	}
}

int32_t Engine::binCenter(uint8_t bin, uint8_t count)
{
	int32_t v = ((int32_t)bin * 4096 + 2048) / (int32_t)count;
	return clampInt(v, 0, 4095);
}

Protocol Engine::effectiveProtocol(Protocol requested, uint8_t digit) const
{
	if (digit == DIG_KP1 || digit == DIG_KP2 || digit == DIG_ST)
		return PROTO_MF;
	if (digit >= DIG_A && digit <= DIG_D)
		return PROTO_DTMF;
	return requested;
}

void Engine::performTap(Page onPage)
{
	if (onPage == PAGE_DIAL && armedNow())
		performDialSelected();
}

void Engine::performDialSelected()
{
	Protocol proto = protocolFromX(rawX_);
	Digit d = selectedDialDigit();
	dialDigitNow(proto, d);
}

void Engine::dialDigitNow(Protocol proto, uint8_t digit)
{
	if (page_ == PAGE_DIAL && digit <= DIG_9)
		recordDialledDigit(proto, digit);
	enqueueJob(proto, digit);
}

void Engine::recordDialledDigit(Protocol proto, uint8_t digit)
{
	DialMemo m;
	m.digit = digit;
	m.protocol = proto;
	m.rateMilliPps = currentDialRateMilliPps();
	m.standard = standard_;

	if (lastDialCount_ < kLastDialMax) {
		lastDial_[lastDialCount_++] = m;
	} else {
		for (int i = 1; i < kLastDialMax; i++)
			lastDial_[i - 1] = lastDial_[i];
		lastDial_[kLastDialMax - 1] = m;
	}
}

void Engine::enqueueCallNumber()
{
	if (lastDialCount_ >= kLastDialMax) {
		for (int i = 0; i < kLastDialMax; i++)
			enqueueStoredJob(lastDial_[i]);
		activeProtocol_ = (Protocol)lastDial_[0].protocol;
		displayProtocol_ = activeProtocol_;
		calledLastDigit_ = lastDial_[kLastDialMax - 1].digit;
	} else {
		for (int i = 0; i < 7; i++)
			enqueueJob(PROTO_DTMF, kFixedNumber[i]);
		activeProtocol_ = PROTO_DTMF;
		displayProtocol_ = activeProtocol_;
		calledLastDigit_ = kFixedNumber[6];
	}
}

void Engine::placeBufferCall(bool fromLine)
{
	clearJobs();
	cancelSit();
	flashTimer_ = 0;
	restartTimer_ = 0;
	activeOutcome_ = lineOutcome_;
	Protocol proto = (bufferLen_ > 0) ? entryProtocol_ : PROTO_DTMF;
	activeProtocol_ = proto;

	if (fromLine) {
		if (p1Patched_ && !p1Filtered_)
			return;
		lineHungUp_ = false;
		bool wasOff = (lineState_ != LS_ON_HOOK);
		prevDesiredHook_ = p1Patched_ ? p1Filtered_ : true;
		if (!wasOff) fireEvent(); // off-hook
		lineState_ = LS_DIALING;
		lineTimer_ = 0;
		ringCycles_ = 0;
		lineSitPending_ = false;
		progTone_.active = false;
		configureProgressTone(4250, 1400);
		if (bufferLen_ > 0) {
			for (uint8_t i = 0; i < bufferLen_; i++)
				enqueueJob(proto, buffer_[i]);
			calledLastDigit_ = buffer_[bufferLen_ - 1];
		} else {
			enqueueCallNumber();
		}
		enqueueJob(PROTO_MF, DIG_ST);
	} else {
		if (bufferLen_ > 0) {
			for (uint8_t i = 0; i < bufferLen_; i++)
				enqueueJob(proto, buffer_[i]);
		}
		enqueueJob(PROTO_MF, DIG_ST);
	}
}

void Engine::beginHookCall()
{
	restartCallFromDialTone();
}

void Engine::restartCallFromDialTone()
{
	bool wasOnHook = (lineState_ == LS_ON_HOOK);
	clearJobs();
	cancelSit();
	flashTimer_ = 0;
	restartTimer_ = 0;
	lineHungUp_ = false;
	activeOutcome_ = lineOutcome_;
	activeProtocol_ = PROTO_DTMF; // LINE always dials standard touch-tone
	lineState_ = LS_DIAL_TONE;
	lineTimer_ = 0;
	lineSubTimer_ = 0;
	lineCadenceOn_ = true;
	ringCycles_ = 0;
	lineSitPending_ = false;
	configureProgressTone(4250, 1400);
	progTone_.active = true;
	if (wasOnHook) fireEvent(); // off-hook
}

void Engine::scheduleLineRestart()
{
	if (page_ != PAGE_LINE) return;
	lineHungUp_ = false;
	// Prevent the hook edge detector from starting immediately while the
	// outcome-change debounce is still running.
	prevDesiredHook_ = p1Patched_ ? p1Filtered_ : true;
	restartTimer_ = 9600; // ~200 ms debounce while sweeping Main
}

void Engine::doHangUp(bool latchHangup)
{
	bool wasActive = (page_ == PAGE_LINE) &&
	                 (lineState_ != LS_ON_HOOK || signallingBusy());
	clearJobs();
	cancelSit();
	progTone_.active = false;
	flashTimer_ = 0;
	restartTimer_ = 0;
	lineSitPending_ = false;
	lineState_ = LS_ON_HOOK;
	lineTimer_ = 0;
	lineSubTimer_ = 0;
	ringCycles_ = 0;
	lineCadenceOn_ = false;
	if (latchHangup) lineHungUp_ = true;
	prevDesiredHook_ = false;
	if (wasActive) fireEvent(); // hang-up
}

void Engine::startFlash()
{
	flashTimer_ = 4800; // 100 ms
	fireEvent();
}

void Engine::enterOutcome(Outcome o)
{
	activeOutcome_ = o;
	clearJobs();
	ringCycles_ = 0;
	lineSitPending_ = false;

	switch (o) {
		case OUT_ANSWER:
		case OUT_NO_ANSWER:
			lineState_ = LS_RINGBACK;
			lineCadenceOn_ = true;
			lineSubTimer_ = (uint32_t)ringOnSamples(rawX_);
			configureProgressTone(4250, 1400);
			progTone_.active = true;
			break;

		case OUT_BUSY:
			lineState_ = LS_BUSY;
			lineTimer_ = 0;
			lineCadenceOn_ = true;
			lineSubTimer_ = 24000; // 0.5 s on
			configureProgressTone(4250, 1400);
			progTone_.active = true;
			break;

		case OUT_REORDER:
			lineState_ = LS_REORDER;
			lineTimer_ = 0;
			lineCadenceOn_ = true;
			lineSubTimer_ = 12000; // 0.25 s on
			configureProgressTone(4250, 1400);
			progTone_.active = true;
			break;

		case OUT_SIT_NC:
		case OUT_SIT_VC: {
			lineState_ = LS_SIT;
			lineSitPending_ = true;
			progTone_.active = false;
			static const SitCode sitNC = {
				{ 9852, 14285, 17767 }, { 18240, 18240, 18240 }
			};
			static const SitCode sitVC = {
				{ 9852, 13706, 17767 }, { 18240, 13152, 18240 }
			};
			triggerSit((o == OUT_SIT_NC) ? &sitNC : &sitVC, false);
			fireEvent(); // SIT start
			break;
		}
		default:
			break;
	}
}

// ---------------------------------------------------------------------------
// Signalling sequencer
// ---------------------------------------------------------------------------
void Engine::enqueueJob(Protocol proto, uint8_t digit)
{
	uint8_t next = (uint8_t)((jobTail_ + 1u) & (kJobQueueSize - 1));
	if (next == jobHead_) return;
	jobQ_[jobTail_].protocol = (uint8_t)proto;
	jobQ_[jobTail_].digit = digit;
	jobQ_[jobTail_].rateMilliPps = currentDialRateMilliPps();
	jobQ_[jobTail_].standard = (uint8_t)standard_;
	jobTail_ = next;
}

void Engine::enqueueStoredJob(const DialMemo& m)
{
	uint8_t next = (uint8_t)((jobTail_ + 1u) & (kJobQueueSize - 1));
	if (next == jobHead_) return;
	jobQ_[jobTail_].protocol = (uint8_t)m.protocol;
	jobQ_[jobTail_].digit = m.digit;
	jobQ_[jobTail_].rateMilliPps = m.rateMilliPps;
	jobQ_[jobTail_].standard = (uint8_t)m.standard;
	jobTail_ = next;
}

void Engine::clearJobs()
{
	jobHead_ = 0;
	jobTail_ = 0;
	jobPhase_ = JOB_IDLE;
	jobTimer_ = 0;
	pulseCount_ = 0;
	pulseIndex_ = 0;
	jobTone_.active = false;
}

void Engine::computePulseDurations()
{
	int32_t rate = curJob_.rateMilliPps;
	if (rate <= 0) rate = currentDialRateMilliPps();
	rate = clampInt(rate, 1000, 30000);
	int32_t period = (48000 * 1000) / rate;
	int32_t r = clampInt(rate, 6000, 12000);
	int32_t jitterQ15 = 327 + ((r - 6000) * 1311) / 6000; // 1%..5%

	uint32_t x = pulseLfsr_;
	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	pulseLfsr_ = x;
	int32_t rnd = (int32_t)(x & 0xFFFFu) - 32768;
	int32_t pr = period * rnd; // |period| <= 16000, |rnd| <= 32768: fits int32
	int32_t jittered = (pr >> 15) * jitterQ15;
	int32_t delta = jittered >> 15;
	int32_t p = period + delta;
	if (p < 100) p = 100;

	int32_t breakQ15 = ((DialStandard)curJob_.standard == STD_EU) ? 21955 : 19988; // 67% / 61%
	int32_t b = (p * breakQ15) >> 15;
	if (b < 1) b = 1;
	if (b >= p) b = p - 1;
	pulseBreakDur_ = b;
	pulseMakeDur_ = p - b;
}

void Engine::startNextJob()
{
	if (jobHead_ == jobTail_) {
		jobPhase_ = JOB_IDLE;
		return;
	}
	curJob_ = jobQ_[jobHead_];
	jobHead_ = (uint8_t)((jobHead_ + 1u) & (kJobQueueSize - 1));
	curJobProto_ = effectiveProtocol((Protocol)curJob_.protocol, curJob_.digit);
	cv1Note_ = noteForDigit(curJob_.digit);
	if (page_ == PAGE_LINE) {
		activeProtocol_ = curJobProto_;
		displayProtocol_ = activeProtocol_;
	}

	int32_t clickLvl = clickLevelFromY(yVal_);

	if (curJobProto_ == PROTO_PULSE) {
		uint8_t d = curJob_.digit;
		if (d >= DIG_1 && d <= DIG_9) pulseCount_ = d;
		else if (d == DIG_0) pulseCount_ = 10;
		else pulseCount_ = 1;
		pulseIndex_ = 0;
		computePulseDurations();
		jobPhase_ = JOB_PULSE_BREAK;
		jobTimer_ = pulseBreakDur_;
		triggerClick(clickLvl);
	} else {
		int32_t f1, f2;
		if (curJobProto_ == PROTO_DTMF) dtmfPair(curJob_.digit, f1, f2);
		else mfPair(curJob_.digit, f1, f2);
		configureTone(jobTone_, f1, f2, true, 650, 650);
		jobTone_.active = true;
		jobPhase_ = JOB_TONE_ON;
		jobTimer_ = 3840; // 80 ms
		triggerClick((clickLvl * 3) / 5);
	}
}

void Engine::finishJob()
{
	jobPhase_ = JOB_IDLE;
	fireEvent(); // digit complete
}

void Engine::tickSignalling()
{
	if (jobPhase_ == JOB_IDLE) {
		if (jobHead_ != jobTail_)
			startNextJob();
		if (jobPhase_ == JOB_IDLE)
			return;
	}

	int32_t clickLvl = clickLevelFromY(yVal_);

	switch (jobPhase_) {
		case JOB_TONE_ON:
			if (--jobTimer_ <= 0) {
				jobTone_.active = false;
				if (jobHead_ != jobTail_) {
					jobPhase_ = JOB_TONE_GAP;
					jobTimer_ = 3840; // 80 ms
				} else {
					finishJob();
				}
			}
			break;

		case JOB_TONE_GAP:
			if (--jobTimer_ <= 0) {
				jobPhase_ = JOB_IDLE;
				startNextJob();
			}
			break;

		case JOB_PULSE_BREAK:
			if (--jobTimer_ <= 0) {
				jobPhase_ = JOB_PULSE_MAKE;
				jobTimer_ = pulseMakeDur_;
			}
			break;

		case JOB_PULSE_MAKE:
			if (--jobTimer_ <= 0) {
				pulseIndex_++;
				if (pulseIndex_ < pulseCount_) {
					computePulseDurations();
					jobPhase_ = JOB_PULSE_BREAK;
					jobTimer_ = pulseBreakDur_;
					triggerClick(clickLvl);
				} else {
					triggerThump((clickLvl * 2) / 3);
					if (jobHead_ != jobTail_) {
						jobPhase_ = JOB_PULSE_GAP;
						jobTimer_ = 38400; // 800 ms inter-digit pause
					} else {
						finishJob();
					}
				}
			}
			break;

		case JOB_PULSE_GAP:
			if (--jobTimer_ <= 0) {
				jobPhase_ = JOB_IDLE;
				startNextJob();
			}
			break;

		default:
			break;
	}
}

// ---------------------------------------------------------------------------
// LINE state machine
// ---------------------------------------------------------------------------
void Engine::tickLineState()
{
	if (page_ != PAGE_LINE) return;

	switch (lineState_) {
		case LS_ON_HOOK:
			progTone_.active = false;
			break;

		case LS_DIAL_TONE:
			progTone_.active = true;
			if (++lineTimer_ >= 48000u) { // 1 s dial tone, then auto-dial
				lineState_ = LS_DIALING;
				lineTimer_ = 0;
				progTone_.active = false;
				enqueueCallNumber();
			}
			break;

		case LS_DIALING:
			progTone_.active = false;
			if (!signallingBusy())
				enterOutcome(activeOutcome_);
			break;

		case LS_RINGBACK: {
			if (lineSubTimer_ == 0)
				lineSubTimer_ = (uint32_t)ringOnSamples(rawX_);
			progTone_.active = lineCadenceOn_;
			if (--lineSubTimer_ == 0) {
				uint32_t onLen = (uint32_t)ringOnSamples(rawX_);
				if (lineCadenceOn_) {
					lineCadenceOn_ = false;
					lineSubTimer_ = onLen;
				} else {
					lineCadenceOn_ = true;
					lineSubTimer_ = onLen;
					ringCycles_++;
					if (activeOutcome_ == OUT_NO_ANSWER) {
						if (ringCycles_ >= (uint32_t)patienceRings(rawX_)) {
							doHangUp(true);
							return;
						}
					} else if (ringCycles_ >= 3u) {
						lineState_ = LS_ANSWERED;
						answeredGeneration_++;
						lineTimer_ = 0;
						progTone_.active = false;
						triggerClick(820); // answer click
						fireEvent(); // answer
						return;
					}
				}
			}
			break;
		}

		case LS_ANSWERED:
			progTone_.active = false;
			break;

		case LS_BUSY:
			progTone_.active = lineCadenceOn_;
			if (--lineSubTimer_ == 0) {
				lineCadenceOn_ = !lineCadenceOn_;
				lineSubTimer_ = 24000; // 0.5 s
			}
			lineTimer_++;
			if (lineTimer_ >= 480000u) // 10 s then hang up
				doHangUp(true);
			break;

		case LS_REORDER:
			progTone_.active = lineCadenceOn_;
			if (--lineSubTimer_ == 0) {
				lineCadenceOn_ = !lineCadenceOn_;
				lineSubTimer_ = 12000; // 0.25 s
			}
			break;

		case LS_SIT:
			progTone_.active = false;
			if (lineSitPending_ && !sitActive_) {
				lineSitPending_ = false;
				lineState_ = LS_SILENCE;
			}
			break;

		case LS_SILENCE:
			progTone_.active = false;
			break;

		default:
			break;
	}
}

// ---------------------------------------------------------------------------
// Tone generation / synthesis
// ---------------------------------------------------------------------------
void Engine::setOscPitch(Osc& o, int32_t freq10)
{
	o.freq10 = freq10;
	o.baseInc = freq10ToBaseInc(freq10);
	o.inc = applyPitchToInc(o.baseInc, pitchCents_);
}

void Engine::configureTone(TonePair& t, int32_t f1, int32_t f2, bool use2,
                            int32_t a1, int32_t a2)
{
	setOscPitch(t.osc[0], f1);
	t.osc[0].on = true;
	t.amp[0] = a1;
	setOscPitch(t.osc[1], f2);
	t.osc[1].on = use2;
	t.amp[1] = a2;
}

void Engine::configureProgressTone(int32_t freq10, int32_t amp)
{
	configureTone(progTone_, freq10, 0, false, amp, 0);
}

void Engine::triggerClick(int32_t level)
{
	if (level > clickEnv_)
		clickEnv_ = level;
}

void Engine::triggerThump(int32_t level)
{
	if (level > thumpEnv_)
		thumpEnv_ = level;
}

int32_t Engine::tickTone(TonePair& t)
{
	int32_t target = t.active ? 32768 : 0;
	if (t.env < target) {
		t.env += 512;
		if (t.env > target) t.env = target;
	} else if (t.env > target) {
		t.env -= 512;
		if (t.env < 0) t.env = 0;
	}
	if (t.env == 0 && !t.active) return 0;

	int32_t sum = 0;
	for (int i = 0; i < 2; i++) {
		Osc& o = t.osc[i];
		if (!o.on || t.amp[i] == 0) continue;
		o.phase += o.inc;
		int32_t s = sineInterp(o.phase);
		sum += (s * t.amp[i]) >> 15;
	}
	return (sum * t.env) >> 15;
}

int32_t Engine::tickClickAndThump()
{
	if (clickEnv_ <= 0 && thumpEnv_ <= 0) return 0;

	noiseState_ ^= noiseState_ << 13;
	noiseState_ ^= noiseState_ >> 17;
	noiseState_ ^= noiseState_ << 5;
	int32_t noise = (int32_t)((int16_t)(noiseState_ >> 16));

	int32_t out = 0;
	if (clickEnv_ > 0) {
		out += (noise * clickEnv_) >> 15;
		clickEnv_ = (clickEnv_ * 32400) >> 15;
		if (clickEnv_ < 4) clickEnv_ = 0;
	}
	if (thumpEnv_ > 0) {
		thumpPhase_ += thumpInc_;
		int32_t s = sineInterp(thumpPhase_);
		out += (s * thumpEnv_) >> 15;
		thumpEnv_ = (thumpEnv_ * 32740) >> 15;
		if (thumpEnv_ < 4) thumpEnv_ = 0;
	}
	return out;
}

void Engine::fireEvent()
{
	eventTimer_ = 96; // ~2 ms Pulse Out 2 trigger
}

void Engine::triggerSit(const SitCode* code, bool loop)
{
	if (!code) return;
	sitCode_ = code;
	sitLoop_ = loop;
	sitInGap_ = false;
	sitSeg_ = 0;
	sitTimer_ = code->dur[0];
	sitActive_ = true;
	configureTone(sitTone_, code->f10[0], 0, false, 1400, 0);
	sitTone_.active = true;
}

void Engine::cancelSit()
{
	sitActive_ = false;
	sitLoop_ = false;
	sitInGap_ = false;
	sitCode_ = nullptr;
	sitTone_.active = false;
}

void Engine::tickSitPlayer()
{
	if (!sitActive_ || !sitCode_) return;
	if (sitInGap_) {
		if (--sitTimer_ <= 0) {
			sitInGap_ = false;
			sitSeg_ = 0;
			sitTimer_ = sitCode_->dur[0];
			configureTone(sitTone_, sitCode_->f10[0], 0, false, 1400, 0);
			sitTone_.active = true;
		}
		return;
	}
	if (--sitTimer_ <= 0) {
		sitSeg_++;
		if (sitSeg_ < 3) {
			sitTimer_ = sitCode_->dur[sitSeg_];
			configureTone(sitTone_, sitCode_->f10[sitSeg_], 0, false, 1400, 0);
			sitTone_.active = true;
		} else {
			sitTone_.active = false;
			if (sitLoop_) {
				sitInGap_ = true;
				sitTimer_ = 48000; // ~1 s silence
			} else {
				sitActive_ = false;
			}
		}
	}
}

void Engine::trigger2600()
{
	phreakMode_ = PH_2600;
	phreakTimer_ = 48000; // 1 s
	phreakGap_ = false;
	phreakBurstsLeft_ = 0;
	configureTone(phreakTone_, 26000, 35000, true, 1400, guardOn_ ? 350 : 0);
	phreakTone_.osc[1].on = guardOn_;
	phreakTone_.active = true;
}

void Engine::triggerCoin(uint8_t kind)
{
	phreakMode_ = PH_COIN;
	phreakGap_ = false;
	if (kind == 0) { // nickel
		phreakBurstsLeft_ = 1;
		phreakOnLen_ = 3168;  // 66 ms
		phreakOffLen_ = 3168;
	} else if (kind == 1) { // dime
		phreakBurstsLeft_ = 2;
		phreakOnLen_ = 3168;
		phreakOffLen_ = 3168;
	} else { // quarter
		phreakBurstsLeft_ = 5;
		phreakOnLen_ = 1584;  // 33 ms
		phreakOffLen_ = 1584;
	}
	phreakTimer_ = phreakOnLen_;
	configureTone(phreakTone_, 17000, 22000, true, 900, 900);
	phreakTone_.active = true;
}

void Engine::tickPhreak()
{
	if (phreakMode_ == PH_NONE) return;
	if (--phreakTimer_ > 0) return;

	if (phreakMode_ == PH_2600) {
		phreakMode_ = PH_NONE;
		phreakTone_.active = false;
		return;
	}
	// PH_COIN
	if (!phreakGap_) {
		if (phreakBurstsLeft_ > 1) {
			phreakBurstsLeft_--;
			phreakGap_ = true;
			phreakTimer_ = phreakOffLen_;
			phreakTone_.active = false;
		} else {
			phreakMode_ = PH_NONE;
			phreakTone_.active = false;
		}
	} else {
		phreakGap_ = false;
		phreakTimer_ = phreakOnLen_;
		phreakTone_.active = true;
	}
}

// ---------------------------------------------------------------------------
// Main per-sample processing
// ---------------------------------------------------------------------------
void Engine::processSample(const Inputs& in, Outputs& out)
{
	sampleCounter_++;
	if (eventTimer_ > 0) eventTimer_--;
	if (pageChangedTimer_ > 0) pageChangedTimer_--;
	pulse1Changed_ = false;
	pulse2EdgeConfirmed_ = false;

	updatePulseFilters(in);

	if (!initialized_) {
		initialized_ = true;
		rawMain_ = clampInt(in.knobMain, 0, 4095);
		rawX_ = clampInt(in.knobX, 0, 4095);
		rawY_ = clampInt(in.knobY, 0, 4095);
		yVal_ = (int16_t)rawY_;
		uint8_t sw = in.switchPos;
		page_ = (sw == 2) ? PAGE_LINE : PAGE_DIAL;
		lastStablePage_ = page_;
		prevSwitch_ = sw;
		downActive_ = (sw == 0);
		pageChangedTimer_ = 0;

		lineState_ = LS_ON_HOOK;
		lineHungUp_ = false;
		prevDesiredHook_ = false;
		restartTimer_ = 0;
		flashTimer_ = 0;

		if (page_ == PAGE_DIAL) {
			lastProtocol_ = protocolFromX(rawX_);
			displayProtocol_ = lastProtocol_;
		} else {
			lastProtocol_ = PROTO_DTMF;
			activeProtocol_ = lastProtocol_;
			displayProtocol_ = activeProtocol_;
			lastRawMainLine_ = rawMain_;
			lastMainLineBin_ = lineOutcomeBin(rawMain_);
			lineOutcome_ = (Outcome)lastMainLineBin_;
		}
	} else {
		handleSwitch(in);
	}

	updateInputsAndPanel(in);

	// Drain a bounded number of keyboard events per sample.
	for (int i = 0; i < 8 && keyTail_ != keyHead_; i++) {
		KeyMsg m;
		m.usage = keyQueue_[keyTail_].usage;
		m.mods = keyQueue_[keyTail_].mods;
		m.pressed = keyQueue_[keyTail_].pressed;
		keyTail_ = (uint8_t)((keyTail_ + 1u) & (kKeyQueueSize - 1));
		handleKey(m);
	}

	if (pulse2EdgeConfirmed_ && page_ == PAGE_DIAL)
		performDialSelected();

	// Hook level edge on LINE: lever Up is off-hook unless latched hung up
	// or overridden low by a patched Pulse In 1.
	if (page_ == PAGE_LINE) {
		bool hookRequested = !lineHungUp_ && (p1Patched_ ? p1Filtered_ : true);
		if (hookRequested != prevDesiredHook_) {
			prevDesiredHook_ = hookRequested;
			if (hookRequested) beginHookCall();
			else doHangUp(false);
		}
		if (restartTimer_ > 0 && --restartTimer_ == 0) {
			if (hookRequested) restartCallFromDialTone();
		}
	} else {
		lineHungUp_ = false;
		prevDesiredHook_ = false;
	}

	offHookEffective_ = (page_ == PAGE_LINE)
		? (!lineHungUp_ && (p1Patched_ ? p1Filtered_ : true))
		: armedNow();

	bool flashActive = flashTimer_ > 0;
	if (flashActive) {
		flashTimer_--;
	} else {
		if (jobPhase_ != JOB_IDLE || jobHead_ != jobTail_)
			tickSignalling();
		if (page_ == PAGE_LINE)
			tickLineState();
	}

	if (sitActive_) tickSitPlayer();
	if (phreakMode_ != PH_NONE) tickPhreak();

	// ---- Audio Out 1 (line) and Audio Out 2 (mechanical/phreak) ----------
	int32_t jobSample = (jobTone_.active || jobTone_.env > 0) ? tickTone(jobTone_) : 0;
	int32_t progSample = (progTone_.active || progTone_.env > 0) ? tickTone(progTone_) : 0;
	int32_t sitSample = (sitTone_.active || sitTone_.env > 0) ? tickTone(sitTone_) : 0;
	int32_t phreakSample = (phreakTone_.active || phreakTone_.env > 0) ? tickTone(phreakTone_) : 0;
	int32_t clickSample = tickClickAndThump();

	bool flashMute = (page_ == PAGE_LINE) && flashActive;
	int32_t linePart = flashMute ? 0 : (jobSample + progSample + sitSample);

	// Line-character macro: Y = 0 clean/wide, Y = 4095 narrow/old-line.
	int32_t y = yVal_;

	// Handset (Audio In 1) opens only when a LINE call has reached ANSWERED.
	// Audio In 2 is only a subtle LINE background bed, scaled by Y, and is
	// completely absent at Y=0 or on DIAL/on-hook.
	bool lineOpen = (page_ == PAGE_LINE) && offHookEffective_ && !flashActive;
	bool answeredOpen = (page_ == PAGE_LINE) && (lineState_ == LS_ANSWERED) && !flashActive;
	bool extAudioOn = in.connected[0] && answeredOpen;
	bool clipOn = answeredOpen && !in.connected[0] && in.answerClipAvailable;
	bool hsOn = extAudioOn || clipOn;
	bool noiseOn = in.connected[1] && lineOpen && (y > 0);

	int32_t hsTarget = hsOn ? 32768 : 0;
	int32_t noiseTarget = noiseOn ? 32768 : 0;
	if (hsEnv_ < hsTarget) { hsEnv_ += 512; if (hsEnv_ > hsTarget) hsEnv_ = hsTarget; }
	else if (hsEnv_ > hsTarget) { hsEnv_ -= 512; if (hsEnv_ < 0) hsEnv_ = 0; }
	if (noiseEnv_ < noiseTarget) { noiseEnv_ += 512; if (noiseEnv_ > noiseTarget) noiseEnv_ = noiseTarget; }
	else if (noiseEnv_ > noiseTarget) { noiseEnv_ -= 512; if (noiseEnv_ < 0) noiseEnv_ = 0; }

	int32_t hsOut = 0, noiseOut = 0;
	if (hsEnv_ > 0 || noiseEnv_ > 0) {
		int32_t lpAlpha = 23593 - (((23593 - 11796) * y) >> 12);
		int32_t hpAlpha = 32276 - (((32276 - 31523) * y) >> 12);
		if (hsEnv_ > 0) {
			int32_t hsSrc = in.connected[0] ? in.audio1 : in.answerSample;
			int32_t hs = hsHP_.process(hsOn ? hsSrc : 0, hpAlpha);
			hs = hsLP_.process(hs, lpAlpha);
			hsOut = ((hs * 18022) >> 15); // ~0.55
			hsOut = (hsOut * hsEnv_) >> 15;
		} else {
			hsHP_ = OnePoleHP{};
			hsLP_ = OnePoleLP{};
		}
		if (noiseEnv_ > 0) {
			int32_t noise = noiseHP_.process(noiseOn ? in.audio2 : 0, hpAlpha);
			noise = noiseLP_.process(noise, lpAlpha);
			// Up to ~0.021 gain at max Y: a faint texture, never a clear source.
			int32_t noiseGain = (y * 700) >> 12;
			noiseOut = (noise * noiseGain) >> 15;
			noiseOut = (noiseOut * noiseEnv_) >> 15;
		} else {
			noiseHP_ = OnePoleHP{};
			noiseLP_ = OnePoleLP{};
		}
	}

	int32_t charSig = hsOut + noiseOut;

	// Quiet old-line hum/drift/hiss only on an active LINE call (Up), never
	// while idling on the DIAL page or during a flash.
	if (page_ == PAGE_LINE && offHookEffective_ && !flashActive) {
		humPhase_ += humInc_;
		int32_t humAmp = (y * 24) >> 12;
		int32_t hum = (sineInterp(humPhase_) * humAmp) >> 15;

		// Very quiet band-limited hiss (~-50 dBFS bed at max Y).
		hissState_ ^= hissState_ << 13;
		hissState_ ^= hissState_ >> 17;
		hissState_ ^= hissState_ << 5;
		int32_t hn = (int32_t)((int16_t)(hissState_ >> 16));
		hissLp_ += ((hn - hissLp_) * 4096) >> 15; // ~1.2 kHz one-pole low-pass
		int32_t hissAmp = (y * 28) >> 12;
		int32_t hiss = (hissLp_ * hissAmp) >> 15;

		int32_t p = (int32_t)(driftPhase_ >> 16);
		int32_t tri = (p < 32768) ? (p * 2 - 32768) : (98303 - p * 2);
		int32_t charQ = y * 8; // 0..~32760 (Q15)
		int32_t drift = (tri * charQ) >> 15;
		drift = (drift * 655) >> 15; // +/-2%
		int32_t gain = 32768 + drift;

		charSig = charSig + hum + hiss;
		charSig = (charSig * gain) >> 15;
		driftPhase_ += 20580u; // ~0.23 Hz
	}

	int32_t mix1 = linePart + clickSample;
	if (!flashMute) mix1 += charSig;
	int32_t mix2 = clickSample + phreakSample;

	out.audio1 = softLimit(mix1);
	out.audio2 = softLimit(mix2);
	out.pulse1 = (jobPhase_ == JOB_PULSE_BREAK);
	out.pulse2 = (eventTimer_ > 0);
	out.cv1Note = cv1Note_;

	int32_t cv2 = 0;
	if (page_ == PAGE_LINE) {
		if (flashTimer_ > 0) {
			cv2 = 0;
		} else {
			switch (lineState_) {
				case LS_ON_HOOK: cv2 = 0; break;
				case LS_DIAL_TONE: cv2 = 1000; break;
				case LS_DIALING: cv2 = 2000; break;
				case LS_RINGBACK: cv2 = 3000; break;
				case LS_ANSWERED: cv2 = 4000; break;
				default: cv2 = 5000; break;
			}
		}
	} else {
		cv2 = signallingBusy() ? 2000 : 0;
	}
	out.cv2Millivolts = cv2;

	// LEDs: left column (0,2,4) protocol, right column (1,3,5) phone state.
	for (int i = 0; i < 6; i++) out.led[i] = false;

	if (displayProtocol_ == PROTO_DTMF) out.led[0] = true;
	else if (displayProtocol_ == PROTO_MF) out.led[2] = true;
	else if (displayProtocol_ == PROTO_PULSE) out.led[4] = true;

	if (page_ == PAGE_DIAL) {
		bool armed = armedNow();
		out.led[1] = armed || (((sampleCounter_ / 24000u) & 1u) == 0);
	} else {
		bool l3;
		switch (lineState_) {
			case LS_ON_HOOK:
				l3 = true; // LINE page active, waiting for hook/Main
				break;
			case LS_DIAL_TONE:
			case LS_RINGBACK:
				l3 = ((sampleCounter_ / 24000u) & 1u) == 0; // slow blink
				break;
			case LS_DIALING:
			case LS_ANSWERED:
				l3 = true;
				break;
			default:
				l3 = ((sampleCounter_ / 6000u) & 1u) == 0; // fast blink failure
				break;
		}
		out.led[3] = l3;
	}

	out.led[5] = in.keyboardConnected;
}

} // namespace trunk

/*
 * TRUNK LINE - portable telephone / phone-phreak engine.
 *
 * Pure C++ (no Pico SDK, no hardware calls) so it can be built and tested on
 * the host and wrapped by a thin ComputerCard adapter on the RP2040.
 *
 * The engine is deliberately fixed-point inside the audio path: only table
 * setup at construction uses floating point.
 */
#ifndef TRUNK_ENGINE_H
#define TRUNK_ENGINE_H

#include <stdint.h>
#include <stddef.h>

namespace trunk {

constexpr int kSampleRate = 48000;
constexpr int kBufferMax = 16;

enum Protocol : uint8_t {
	PROTO_DTMF = 0,
	PROTO_MF = 1,
	PROTO_PULSE = 2,
	PROTO_COUNT = 3
};

enum Outcome : uint8_t {
	OUT_ANSWER = 0,
	OUT_BUSY = 1,
	OUT_REORDER = 2,
	OUT_SIT_NC = 3,
	OUT_SIT_VC = 4,
	OUT_NO_ANSWER = 5,
	OUT_COUNT = 6
};

// Digits 0..9 are their numeric values; the rest are telephone signals.
enum Digit : uint8_t {
	DIG_0 = 0,
	DIG_1 = 1,
	DIG_2 = 2,
	DIG_3 = 3,
	DIG_4 = 4,
	DIG_5 = 5,
	DIG_6 = 6,
	DIG_7 = 7,
	DIG_8 = 8,
	DIG_9 = 9,
	DIG_KP1 = 10,
	DIG_KP2 = 11,
	DIG_ST = 12,
	DIG_A = 13,
	DIG_B = 14,
	DIG_C = 15,
	DIG_D = 16,
	DIG_COUNT = 17
};

enum Page : uint8_t {
	PAGE_DIAL = 0,
	PAGE_LINE = 1
};

enum LineState : uint8_t {
	LS_ON_HOOK = 0,
	LS_DIAL_TONE = 1,
	LS_DIALING = 2,
	LS_RINGBACK = 3,
	LS_ANSWERED = 4,
	LS_BUSY = 5,
	LS_REORDER = 6,
	LS_SIT = 7,
	LS_SILENCE = 8,
	LS_COUNT = 9
};

enum DialStandard : uint8_t {
	STD_EU = 0, // 33% make / 67% break
	STD_US = 1  // 39% make / 61% break
};

struct Inputs {
	// Signed 12-bit, matching ComputerCard AudioIn1/2 and CVIn1/2 (-2048..2047).
	int16_t audio1 = 0;
	int16_t audio2 = 0;
	int16_t cv1 = 0;
	int16_t cv2 = 0;

	bool pulse1 = false;
	bool pulse2 = false;

	// Order matches ComputerCard::Input:
	// 0=Audio1, 1=Audio2, 2=CV1, 3=CV2, 4=Pulse1, 5=Pulse2.
	bool connected[6] = { false, false, false, false, false, false };

	// 0..4095, smoothed by ComputerCard.
	int16_t knobMain = 0;
	int16_t knobX = 0;
	int16_t knobY = 0;

	// 0 = Down (momentary), 1 = Middle (rest / DIAL), 2 = Up (LINE / hook).
	uint8_t switchPos = 1;

	bool keyboardConnected = false;

	// Recorded answer clip from the USB sample stick, already scaled to the
	// engine's ~12-bit range. Only mixed in on LINE ANSWERED when Audio In 1 is
	// unpatched.
	int16_t answerSample = 0;
	bool answerClipAvailable = false;
};

struct Outputs {
	int16_t audio1 = 0;
	int16_t audio2 = 0;
	bool pulse1 = false;
	bool pulse2 = false;
	uint8_t cv1Note = 60;       // MIDI note, 1V/oct calibrated by adapter
	int32_t cv2Millivolts = 0;  // 0..5000 mV, calibrated by adapter
	bool led[6] = { false, false, false, false, false, false };
};

class Engine {
public:
	Engine();

	// Called once per 48 kHz sample. Allocation-free, bounded work.
	void processSample(const Inputs& in, Outputs& out);

	// Thread-safe single-producer (core 0 -> core 1) key event queue.
	// usage is a USB HID keyboard usage code, mods is the HID modifier byte.
	bool pushKey(uint8_t usage, uint8_t mods, bool pressed);

	// Debug/state accessors for host tests and the firmware adapter.
	Page page() const { return page_; }
	LineState lineState() const { return lineState_; }
	bool offHook() const { return page_ == PAGE_LINE && offHookEffective_; }
	Protocol displayProtocol() const { return displayProtocol_; }
	Outcome selectedOutcome() const { return lineOutcome_; }
	Protocol lastProtocol() const { return lastProtocol_; }
	DialStandard dialStandard() const { return standard_; }
	uint8_t bufferLength() const { return bufferLen_; }
	const uint8_t* bufferDigits() const { return buffer_; }
	bool guardToneOn() const { return guardOn_; }
	bool dialArmed() const { return armedNow(); }
	Digit selectedDialDigit() const;
	int32_t pulseRateMilliPps() const;

	// Rolling last-10-dialled memory (only filled by DIAL-page digit events and
	// used by LINE once all 10 slots have been collected).
	struct DialMemo {
		uint8_t digit = 0;
		Protocol protocol = PROTO_DTMF;
		int32_t rateMilliPps = 10000;
		DialStandard standard = STD_EU;
	};
	static constexpr int kLastDialMax = 10;
	uint8_t lastDialCount() const { return lastDialCount_; }
	const DialMemo& lastDialEntry(uint8_t i) const { return lastDial_[i % kLastDialMax]; }
	uint8_t calledLastDigit() const { return calledLastDigit_; }
	uint32_t answeredGeneration() const { return answeredGeneration_; }

private:
	// ---- key queue ---------------------------------------------------------
	struct KeyMsg {
		uint8_t usage;
		uint8_t mods;
		uint8_t pressed;
	};
	static constexpr int kKeyQueueSize = 64;
	volatile KeyMsg keyQueue_[kKeyQueueSize];
	volatile uint8_t keyHead_ = 0;
	volatile uint8_t keyTail_ = 0;

	// ---- oscillator / tone helpers ----------------------------------------
	struct Osc {
		uint32_t phase = 0;
		uint32_t baseInc = 0;
		uint32_t inc = 0;
		int32_t freq10 = 0; // frequency in tenths of Hz
		bool on = false;
	};
	struct TonePair {
		Osc osc[2];
		int32_t env = 0; // 0..32768, ~1.3 ms ramp
		bool active = false;
		int32_t amp[2] = { 0, 0 };
	};

	struct OnePoleHP {
		int32_t xPrev = 0;
		int32_t yPrev = 0;
		int32_t process(int32_t x, int32_t alpha);
	};
	struct OnePoleLP {
		int32_t yPrev = 0;
		int32_t process(int32_t x, int32_t alpha);
	};

	// ---- sequencer ---------------------------------------------------------
	enum JobPhase : uint8_t {
		JOB_IDLE = 0,
		JOB_TONE_ON,
		JOB_TONE_GAP,
		JOB_PULSE_BREAK,
		JOB_PULSE_MAKE,
		JOB_PULSE_GAP
	};
	struct DialJob {
		uint8_t protocol;
		uint8_t digit;
		int32_t rateMilliPps;
		uint8_t standard;
	};
	static constexpr int kJobQueueSize = 32;
	DialJob jobQ_[kJobQueueSize];
	uint8_t jobHead_ = 0;
	uint8_t jobTail_ = 0;
	JobPhase jobPhase_ = JOB_IDLE;
	DialJob curJob_ = { PROTO_DTMF, DIG_1, 10000, STD_EU };
	Protocol curJobProto_ = PROTO_DTMF;
	int32_t jobTimer_ = 0;
	uint8_t pulseIndex_ = 0;
	uint8_t pulseCount_ = 0;
	int32_t pulseBreakDur_ = 0;
	int32_t pulseMakeDur_ = 0;
	uint32_t pulseLfsr_ = 0x12345678u;

	// ---- line state machine ------------------------------------------------
	LineState lineState_ = LS_ON_HOOK;
	uint32_t lineTimer_ = 0;
	uint32_t lineSubTimer_ = 0;
	bool lineCadenceOn_ = false;
	uint32_t ringCycles_ = 0;
	Outcome activeOutcome_ = OUT_ANSWER;
	Protocol activeProtocol_ = PROTO_DTMF;
	bool lineSitPending_ = false;

	// hook / switch
	bool lineHungUp_ = false;   // stays on-hook while lever is Up until reset
	bool dialArmed_ = true;
	bool prevDesiredHook_ = false;
	uint32_t restartTimer_ = 0; // debounce for LINE outcome changes
	int32_t flashTimer_ = 0;
	uint16_t eventTimer_ = 0;

	// ---- page & panel ------------------------------------------------------
	bool initialized_ = false;
	Page lastStablePage_ = PAGE_DIAL;
	Page page_ = PAGE_DIAL;
	uint8_t prevSwitch_ = 1;
	uint32_t pageChangedTimer_ = 0;
	bool downActive_ = false;

	int32_t rawMain_ = 0;
	int32_t rawX_ = 0;
	int32_t rawY_ = 2048;
	int16_t yVal_ = 2048;
	uint8_t lastMainLineBin_ = 0;
	int32_t lastRawMainLine_ = 0;

	// ---- keyboard / typed-number buffer -----------------------------------
	uint8_t buffer_[kBufferMax] = {};
	uint8_t bufferLen_ = 0;
	Protocol entryProtocol_ = PROTO_DTMF;
	Outcome lineOutcome_ = OUT_ANSWER;
	Protocol lastProtocol_ = PROTO_DTMF;
	Protocol displayProtocol_ = PROTO_DTMF;
	DialStandard standard_ = STD_EU;
	bool guardOn_ = false;
	bool spaceDown_ = false;
	uint64_t spaceDownSample_ = 0;

	// Rolling last-10-dialled memory. Slots are oldest -> newest once full.
	DialMemo lastDial_[kLastDialMax] = {};
	uint8_t lastDialCount_ = 0;
	uint8_t calledLastDigit_ = 9; // 867-5309 ends in 9 until another call is set
	uint32_t answeredGeneration_ = 0;

	// ---- input conditioning ------------------------------------------------
	bool p1Patched_ = false;
	bool p2Patched_ = false;
	bool prevP1Patched_ = false;
	bool prevP2Patched_ = false;
	bool p1LastRaw_ = false;
	bool p2LastRaw_ = false;
	uint8_t p1Stable_ = 0;
	uint8_t p2Stable_ = 0;
	bool p1Filtered_ = false;
	bool p2Filtered_ = false;
	int32_t p2IgnoreTimer_ = 0;

	int32_t lastCv2Raw_ = 0;
	bool cv2Connected_ = false;
	int32_t cv1Zone_ = 0;
	bool cv1HaveZone_ = false;
	bool cv1Connected_ = false;
	int32_t pitchCents_ = 0;
	bool pulse1Changed_ = false;
	bool pulse2EdgeConfirmed_ = false;
	bool offHookEffective_ = false;

	// ---- synthesis state ---------------------------------------------------
	TonePair jobTone_;
	TonePair progTone_;
	TonePair sitTone_;
	TonePair phreakTone_;

	struct SitCode {
		int32_t f10[3];
		int32_t dur[3];
	};
	bool sitActive_ = false;
	bool sitLoop_ = false;
	bool sitInGap_ = false;
	const SitCode* sitCode_ = nullptr;
	uint8_t sitSeg_ = 0;
	int32_t sitTimer_ = 0;

	enum PhreakMode : uint8_t { PH_NONE = 0, PH_2600, PH_COIN };
	PhreakMode phreakMode_ = PH_NONE;
	bool phreakGap_ = false;
	int32_t phreakTimer_ = 0;
	uint8_t phreakBurstsLeft_ = 0;
	int32_t phreakOnLen_ = 0;
	int32_t phreakOffLen_ = 0;

	int32_t clickEnv_ = 0;
	int32_t thumpEnv_ = 0;
	uint32_t noiseState_ = 0x9E3779B9u;
	uint32_t thumpPhase_ = 0;
	uint32_t thumpInc_ = 0;
	uint32_t humPhase_ = 0;
	uint32_t humInc_ = 0;
	uint32_t driftPhase_ = 0;
	uint32_t hissState_ = 0x7F4A7C15u;
	int32_t hissLp_ = 0;
	int32_t hsEnv_ = 0;
	int32_t noiseEnv_ = 0;
	OnePoleHP hsHP_;
	OnePoleLP hsLP_;
	OnePoleHP noiseHP_;
	OnePoleLP noiseLP_;

	uint64_t sampleCounter_ = 0;
	uint8_t cv1Note_ = 60; // C4

	// ---- internal helpers --------------------------------------------------
	void updateInputsAndPanel(const Inputs& in);
	void updatePulseFilters(const Inputs& in);
	void handleSwitch(const Inputs& in);
	void onPageChange(Page oldPage, Page newPage);

	void handleKey(const KeyMsg& msg);
	void handleKeyPress(uint8_t usage, uint8_t mods);
	void handleSpaceRelease();

	void appendBuffer(uint8_t d);
	void cycleOutcome();

	void performTap(Page onPage);
	void performDialSelected();
	void dialDigitNow(Protocol proto, uint8_t digit);
	void recordDialledDigit(Protocol proto, uint8_t digit);
	void enqueueCallNumber();
	void placeBufferCall(bool fromLine);
	void enterOutcome(Outcome o);
	void beginHookCall();
	void restartCallFromDialTone();
	void scheduleLineRestart();
	void doHangUp(bool latchHangup);
	void startFlash();

	// signalling
	void enqueueJob(Protocol proto, uint8_t digit);
	void enqueueStoredJob(const DialMemo& m);
	void clearJobs();
	bool signallingBusy() const { return jobPhase_ != JOB_IDLE || jobHead_ != jobTail_; }
	void tickSignalling();
	void startNextJob();
	void finishJob();
	void computePulseDurations();
	int32_t currentDialRateMilliPps() const;
	Protocol effectiveProtocol(Protocol requested, uint8_t digit) const;

	// line state
	void tickLineState();
	void configureProgressTone(int32_t freq10, int32_t amp);
	void tickSitPlayer();
	void triggerSit(const SitCode* code, bool loop);
	void cancelSit();
	void tickPhreak();
	void trigger2600();
	void triggerCoin(uint8_t kind); // 0=nickel,1=dime,2=quarter
	void refreshPitch();
	void refreshActiveOscPitch(TonePair& t);

	// synthesis
	void setOscPitch(Osc& o, int32_t freq10);
	void configureTone(TonePair& t, int32_t f1, int32_t f2, bool use2,
	                   int32_t a1, int32_t a2);
	int32_t tickTone(TonePair& t);
	void triggerClick(int32_t level);
	void triggerThump(int32_t level);
	int32_t tickClickAndThump();
	void fireEvent();

	bool armedNow() const;
	Protocol protocolFromX(int32_t x) const;
	int32_t xPulseRateMilli(int32_t x) const;
	int32_t ringOnSamples(int32_t x) const;
	int32_t patienceRings(int32_t x) const;
	static uint8_t mainDialBin(int32_t v);
	static uint8_t lineOutcomeBin(int32_t v);
	static Digit dialBinToDigit(uint8_t bin);
	static Digit cvZoneToDigit(uint8_t zone);
	static uint8_t noteForDigit(uint8_t digit);
	static int32_t binCenter(uint8_t bin, uint8_t count);
};

} // namespace trunk

#endif

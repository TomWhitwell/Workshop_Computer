/*
 * TRUNK LINE - a telephone / phone-phreak card for the Music Thing Modular
 * Workshop Computer.
 *
 * Thin firmware adapter around trunk::Engine:
 *   - Core 0: TinyUSB host stack for an optional USB keyboard or FAT/exFAT
 *     sample stick (mutually exclusive on the single host socket), FatFs and
 *     root-directory WAV streaming.
 *   - Core 1: ComputerCard audio engine at 48 kHz.
 *
 * Sound-only instrument: there is no line interface and it must never be
 * patched to a live PSTN line.
 */
#include "ComputerCard.h"
#include "clip_logic.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "tusb.h"
#include "ff.h"
#include "trunk_engine.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#if TUSB_VERSION_NUMBER < 2100
#error "TinyUSB older than 0.21 reads USB sticks too slowly; configure with -DPICO_TINYUSB_PATH=<tinyusb 0.21 or later>"
#endif

#define MAX_REPORT 4

// ---------------------------------------------------------------------------
// Shared between core 0 (USB / FatFs) and core 1 (audio)
// ---------------------------------------------------------------------------
static constexpr uint32_t kRingSize = 32768; // power of two
static constexpr uint32_t kRingMask = kRingSize - 1;
static constexpr uint32_t kIoChunk = 4096;   // divides kRingSize, 512-byte multiple
static uint8_t __attribute__((aligned(4))) ringBuf[kRingSize];
static volatile uint32_t ringWritePos = 0; // bytes ever written by core 0
static volatile uint32_t ringReadPos = 0;  // bytes ever consumed by core 1

enum class ClipMode : uint8_t { Idle = 0, Play = 1 };
static volatile bool clipModeRequest = false;
static volatile ClipMode pendingClipMode = ClipMode::Idle;
static volatile uint32_t pendingClipChannels = 1;
static volatile uint32_t pendingClipRateStep = 65536;
static volatile int32_t pendingClipFrames = 0;

// Core 1 -> core 0 clip request. RequestSeq increments for each answered call;
// KeepPlaying goes false when the call ends, Audio In 1 is patched, or the clip
// reaches its end.
static volatile bool clipKeepPlaying = false;
static volatile uint32_t clipRequestSeq = 0;
static volatile uint8_t clipRequestDigit = 0;

static struct {
	uint8_t report_count;
	tuh_hid_report_info_t report_info[MAX_REPORT];
} hid_info[CFG_TUH_HID];

class TrunkLineCard : public ComputerCard
{
public:
	trunk::Engine engine;

	static TrunkLineCard *card;

	static void core1()
	{
		card->Run();
	}

	static void setCard(TrunkLineCard *c) { card = c; }

	// ---- USB keyboard helpers (called from Core 0 callbacks) --------------
	static bool KeyInReport(hid_keyboard_report_t const *r, uint8_t kc)
	{
		for (int i = 0; i < 6; i++)
			if (r->keycode[i] == kc)
				return true;
		return false;
	}

	static void ProcessKeyboard(hid_keyboard_report_t const *r)
	{
		if (!card) return;
		for (int i = 0; i < 6; i++) {
			uint8_t kc = r->keycode[i];
			if (kc != 0 && !KeyInReport(&prev_report, kc))
				card->engine.pushKey(kc, r->modifier, true);
		}
		for (int i = 0; i < 6; i++) {
			uint8_t kc = prev_report.keycode[i];
			if (kc != 0 && !KeyInReport(r, kc))
				card->engine.pushKey(kc, prev_report.modifier, false);
		}
		prev_report = *r;
	}

	static void ResetKeyboard() { prev_report = {}; }

	static void SetKeyboardConnected(uint8_t instance, bool on)
	{
		if (instance >= CFG_TUH_HID) return;
		if (on) {
			if (!kbInstance[instance]) { kbInstance[instance] = true; kbCount++; }
		} else {
			if (kbInstance[instance]) { kbInstance[instance] = false; kbCount--; }
		}
		keyboardConnected = (kbCount > 0);
	}

	// ---- Core 1 audio callback --------------------------------------------
	virtual void ProcessSample()
	{
		handleClipModeRequest();

		trunk::Inputs in;
		bool cAudio1 = Connected(Input::Audio1);
		bool cAudio2 = Connected(Input::Audio2);
		// Belt-and-braces: the engine also gates by Connected(), but zero
		// unpatched audio inputs here too so no ADC noise can seep in.
		in.audio1 = cAudio1 ? AudioIn1() : 0;
		in.audio2 = cAudio2 ? AudioIn2() : 0;
		in.cv1 = CVIn1();
		in.cv2 = CVIn2();
		in.pulse1 = PulseIn1();
		in.pulse2 = PulseIn2();

		in.connected[0] = cAudio1;
		in.connected[1] = cAudio2;
		in.connected[2] = Connected(Input::CV1);
		in.connected[3] = Connected(Input::CV2);
		in.connected[4] = Connected(Input::Pulse1);
		in.connected[5] = Connected(Input::Pulse2);

		in.knobMain = (int16_t)KnobVal(Knob::Main);
		in.knobX = (int16_t)KnobVal(Knob::X);
		in.knobY = (int16_t)KnobVal(Knob::Y);
		in.switchPos = (uint8_t)SwitchVal();
		in.keyboardConnected = keyboardConnected;

		int16_t clipSample = 0;
		bool clipAvailable = false;
		if (clipMode_ == ClipMode::Play && clipFrames_ > 0 &&
		    clipFrame_ < (uint32_t)clipFrames_) {
			clipAvailable = true;
			int32_t s = 0;
			if (readClipSample(s)) clipSample = (int16_t)s;
		}
		in.answerSample = clipSample;
		in.answerClipAvailable = clipAvailable;

		trunk::Outputs out;
		engine.processSample(in, out);
		updateClipRequest(in);

		AudioOut1(out.audio1);
		AudioOut2(out.audio2);
		if (out.pulse1 != lastPulse1_) { PulseOut1(out.pulse1); lastPulse1_ = out.pulse1; }
		if (out.pulse2 != lastPulse2_) { PulseOut2(out.pulse2); lastPulse2_ = out.pulse2; }

		// Only touch the calibration-heavy CV/PMW paths when a value changes;
		// keeps the audio ISR comfortably inside the 20 us budget.
		if (!outputsValid_ || out.cv1Note != lastCv1Note_) {
			if (CVOutsCalibrated()) {
				CVOut1MIDINote(out.cv1Note);
			} else {
				int32_t noteVal = ((int32_t)out.cv1Note - 60) * 28;
				if (noteVal < -2048) noteVal = -2048;
				if (noteVal > 2047) noteVal = 2047;
				CVOut1((int16_t)noteVal);
			}
			lastCv1Note_ = out.cv1Note;
		}
		if (!outputsValid_ || out.cv2Millivolts != lastCv2Mv_) {
			if (CVOutsCalibrated()) {
				CVOut2Millivolts(out.cv2Millivolts);
			} else {
				int32_t cv2Val = (out.cv2Millivolts * 4096) / 12000;
				CVOut2((int16_t)cv2Val);
			}
			lastCv2Mv_ = out.cv2Millivolts;
		}

		for (uint32_t i = 0; i < 6; i++) {
			if (!outputsValid_ || out.led[i] != lastLed_[i]) {
				LedOn(i, out.led[i]);
				lastLed_[i] = out.led[i];
			}
		}
		outputsValid_ = true;
	}

private:
	static hid_keyboard_report_t prev_report;
	static bool kbInstance[CFG_TUH_HID];
	static uint8_t kbCount;
	static volatile bool keyboardConnected;
	bool outputsValid_ = false;
	bool lastPulse1_ = false;
	bool lastPulse2_ = false;
	uint8_t lastCv1Note_ = 0;
	int32_t lastCv2Mv_ = -1;
	bool lastLed_[6] = {};

	// ---- Core 1 answer-clip playback --------------------------------------
	ClipMode clipMode_ = ClipMode::Idle;
	uint32_t clipChannels_ = 1;
	uint32_t clipBlockAlign_ = 2;
	int32_t clipRateStep_ = 65536; // file sample rate / 48 kHz, 16.16
	int32_t clipFrames_ = 0;
	uint32_t clipFrame_ = 0;
	uint32_t clipFrac_ = 0;
	uint32_t seenAnsweredGen_ = 0;

	static int32_t interp(int32_t a, int32_t b, int32_t frac12)
	{
		return a + (((b - a) * frac12) >> 12);
	}

	void handleClipModeRequest()
	{
		if (!clipModeRequest) return;
		clipMode_ = pendingClipMode;
		if (clipMode_ == ClipMode::Play) {
			clipChannels_ = pendingClipChannels;
			clipBlockAlign_ = clipChannels_ * 2;
			clipRateStep_ = (int32_t)pendingClipRateStep;
			clipFrames_ = pendingClipFrames;
			clipFrame_ = 0;
			clipFrac_ = 0;
			ringWritePos = 0; // core 0 is waiting on clipModeRequest
			ringReadPos = 0;
		} else {
			clipFrames_ = 0;
			clipFrame_ = 0;
			clipFrac_ = 0;
		}
		__dmb();
		clipModeRequest = false;
	}

	bool readClipSample(int32_t &out)
	{
		if (clipFrame_ >= (uint32_t)clipFrames_) return false;
		uint32_t pos = clipFrame_ * clipBlockAlign_;
		bool haveNext = (clipFrame_ + 1u) < (uint32_t)clipFrames_;
		int32_t need = (int32_t)(haveNext ? 2u * clipBlockAlign_ : clipBlockAlign_);
		// Signed difference: core 1 can briefly lead core 0 on an underrun.
		if ((int32_t)(ringWritePos - pos) < need) return false;

		const int16_t *a = (const int16_t *)(ringBuf + (pos & kRingMask));
		const int16_t *b = haveNext ? (const int16_t *)(ringBuf + ((pos + clipBlockAlign_) & kRingMask)) : a;
		int32_t frac12 = (int32_t)(clipFrac_ >> 4);
		int32_t left = interp(a[0], b[0], frac12);
		out = left >> 4; // 16-bit PCM -> engine ~12-bit range

		uint32_t f = clipFrac_ + (uint32_t)clipRateStep_;
		clipFrame_ += f >> 16;
		clipFrac_ = f & 0xFFFFu;
		__dmb();
		ringReadPos = clipFrame_ * clipBlockAlign_;
		return true;
	}

	void updateClipRequest(const trunk::Inputs &in)
	{
		bool answered = (engine.page() == trunk::PAGE_LINE) &&
		                (engine.lineState() == trunk::LS_ANSWERED);
		if (answered) {
			uint32_t gen = engine.answeredGeneration();
			if (gen != seenAnsweredGen_) {
				seenAnsweredGen_ = gen;
				if (!in.connected[0]) {
					clipRequestDigit = engine.calledLastDigit();
					clipKeepPlaying = true;
					__dmb();
					clipRequestSeq = clipRequestSeq + 1;
				}
			}
		} else {
			if (clipKeepPlaying) {
				clipKeepPlaying = false;
				__dmb();
			}
		}
		if (in.connected[0] && clipKeepPlaying) {
			clipKeepPlaying = false;
			__dmb();
		}
		if (clipMode_ == ClipMode::Play && clipFrames_ > 0 &&
		    clipFrame_ >= (uint32_t)clipFrames_ && clipKeepPlaying) {
			clipKeepPlaying = false;
			__dmb();
		}
	}
};

TrunkLineCard *TrunkLineCard::card = nullptr;
hid_keyboard_report_t TrunkLineCard::prev_report = {};
bool TrunkLineCard::kbInstance[CFG_TUH_HID] = {};
uint8_t TrunkLineCard::kbCount = 0;
volatile bool TrunkLineCard::keyboardConnected = false;

//////////////////////////////////////////////////////////////////////////////
// TinyUSB host callbacks
//////////////////////////////////////////////////////////////////////////////

void tuh_hid_mount_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *desc_report, uint16_t desc_len)
{
	uint8_t proto = tuh_hid_interface_protocol(dev_addr, instance);
	if (proto == HID_ITF_PROTOCOL_NONE) {
		hid_info[instance].report_count = tuh_hid_parse_report_descriptor(
		    hid_info[instance].report_info, MAX_REPORT, desc_report, desc_len);
	}
	if (proto == HID_ITF_PROTOCOL_KEYBOARD) {
		TrunkLineCard::SetKeyboardConnected(instance, true);
	} else if (proto == HID_ITF_PROTOCOL_NONE) {
		for (uint8_t i = 0; i < hid_info[instance].report_count; i++) {
			tuh_hid_report_info_t *info = &hid_info[instance].report_info[i];
			if (info->usage_page == HID_USAGE_PAGE_DESKTOP &&
			    info->usage == HID_USAGE_DESKTOP_KEYBOARD)
				TrunkLineCard::SetKeyboardConnected(instance, true);
		}
	}
	tuh_hid_receive_report(dev_addr, instance);
}

void tuh_hid_umount_cb(uint8_t dev_addr, uint8_t instance)
{
	(void)dev_addr;
	TrunkLineCard::SetKeyboardConnected(instance, false);
	TrunkLineCard::ResetKeyboard();
	if (instance < CFG_TUH_HID)
		hid_info[instance] = {};
}

void tuh_hid_report_received_cb(uint8_t dev_addr, uint8_t instance, uint8_t const *report, uint16_t len)
{
	uint8_t proto = tuh_hid_interface_protocol(dev_addr, instance);
	if (proto == HID_ITF_PROTOCOL_KEYBOARD) {
		TrunkLineCard::ProcessKeyboard((hid_keyboard_report_t const *)report);
	} else if (proto == HID_ITF_PROTOCOL_NONE) {
		uint8_t rpt_count = hid_info[instance].report_count;
		tuh_hid_report_info_t *arr = hid_info[instance].report_info;
		tuh_hid_report_info_t *info = nullptr;
		if (rpt_count == 1 && arr[0].report_id == 0) {
			info = &arr[0];
		} else if (len > 0) {
			for (uint8_t i = 0; i < rpt_count; i++) {
				if (report[0] == arr[i].report_id) {
					info = &arr[i];
					report++;
					len--;
					break;
				}
			}
		}
		if (info && info->usage_page == HID_USAGE_PAGE_DESKTOP &&
		    info->usage == HID_USAGE_DESKTOP_KEYBOARD &&
		    len >= sizeof(hid_keyboard_report_t)) {
			TrunkLineCard::ProcessKeyboard((hid_keyboard_report_t const *)report);
		}
	}
	tuh_hid_receive_report(dev_addr, instance);
}

//////////////////////////////////////////////////////////////////////////////
// Core 0: USB sample stick, FatFs and root-folder WAV streaming
//////////////////////////////////////////////////////////////////////////////

static FATFS fatFs;
static FIL wavFile;

static constexpr int kMaxClips = 32;
static constexpr int kClipNameLen = 64;
static char clipNames[kMaxClips][kClipNameLen];
static int clipCount = 0;
static bool driveReady = false;
static bool driveAttempted = false;
static uint32_t handledClipSeq = 0;
static int lastPlayedClip = -1;
static uint32_t clipRngState = 0x9E3779B9u;

static uint16_t le16(const uint8_t *p)
{
	return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

struct WavFormat {
	uint32_t channels = 0;
	uint32_t sampleRate = 0;
	uint32_t blockAlign = 0;
	FSIZE_t dataOffset = 0;
	uint32_t dataBytes = 0;
};

// Parse RIFF/WAVE chunks, skipping metadata until "data". Accepts uncompressed
// 16-bit PCM, mono or stereo, 1-192 kHz (same as the 538 card).
static bool parseWav(FIL *fil, WavFormat &fmt)
{
	uint8_t buf[40];
	UINT br;

	if (f_read(fil, buf, 12, &br) != FR_OK || br != 12) return false;
	if (memcmp(buf, "RIFF", 4) != 0 || memcmp(buf + 8, "WAVE", 4) != 0) return false;

	bool haveFmt = false;
	uint32_t format = 0, bits = 0;
	while (true) {
		if (f_read(fil, buf, 8, &br) != FR_OK || br != 8) return false;
		uint32_t chunkSize = le32(buf + 4);
		FSIZE_t chunkData = f_tell(fil);

		if (memcmp(buf, "fmt ", 4) == 0) {
			UINT n = (chunkSize < sizeof(buf)) ? chunkSize : sizeof(buf);
			if (n < 16 || f_read(fil, buf, n, &br) != FR_OK || br != n)
				return false;
			format = le16(buf);
			fmt.channels = le16(buf + 2);
			fmt.sampleRate = le32(buf + 4);
			fmt.blockAlign = le16(buf + 12);
			bits = le16(buf + 14);
			if (format == 0xFFFE && n >= 26) // WAVE_FORMAT_EXTENSIBLE
				format = le16(buf + 24);
			haveFmt = true;
		} else if (memcmp(buf, "data", 4) == 0) {
			if (!haveFmt) return false;
			FSIZE_t left = f_size(fil) - chunkData;
			fmt.dataOffset = chunkData;
			fmt.dataBytes = (chunkSize < left) ? chunkSize : (uint32_t)left;
			break;
		}

		if (f_lseek(fil, chunkData + chunkSize + (chunkSize & 1)) != FR_OK)
			return false;
	}

	if (format != 1 || bits != 16 ||
	    (fmt.channels != 1 && fmt.channels != 2) ||
	    fmt.blockAlign != fmt.channels * 2 ||
	    fmt.sampleRate < 1000 || fmt.sampleRate > 192000)
		return false;
	fmt.dataBytes -= fmt.dataBytes % fmt.blockAlign;
	return fmt.dataBytes > 0;
}

static bool isWavFile(const FILINFO &info)
{
	const char *name = info.fname;
	size_t len = strlen(name);
	if ((info.fattrib & (AM_DIR | AM_HID | AM_SYS)) || name[0] == '.' || len < 4)
		return false;
	return strcasecmp(name + len - 4, ".wav") == 0;
}

// Prove the root is actually listable before treating the volume as ready.
static bool __attribute__((noinline)) rootIsReadable()
{
	DIR dir;
	if (f_opendir(&dir, "/") != FR_OK) return false;
	FILINFO info;
	FRESULT fr = f_readdir(&dir, &info);
	f_closedir(&dir);
	return fr == FR_OK;
}

static void scanRootClips()
{
	clipCount = 0;
	DIR dir;
	FILINFO info;
	if (f_opendir(&dir, "/") != FR_OK) return;
	while (f_readdir(&dir, &info) == FR_OK && info.fname[0] != 0 &&
	       clipCount < kMaxClips) {
		if (!isWavFile(info)) continue;
		if (strlen(info.fname) >= kClipNameLen) continue;
		snprintf(clipNames[clipCount], kClipNameLen, "%s", info.fname);
		clipCount++;
	}
	f_closedir(&dir);
	// Deterministic order for the random pool.
	for (int i = 1; i < clipCount; i++) {
		char tmp[kClipNameLen];
		strcpy(tmp, clipNames[i]);
		int j = i - 1;
		while (j >= 0 && strcasecmp(clipNames[j], tmp) > 0) {
			strcpy(clipNames[j + 1], clipNames[j]);
			j--;
		}
		strcpy(clipNames[j + 1], tmp);
	}
}

static void waitClipMode(ClipMode mode, uint32_t channels = 1,
                         uint32_t sampleRate = 48000, int32_t numFrames = 0)
{
	pendingClipMode = mode;
	pendingClipChannels = channels;
	pendingClipRateStep = (uint32_t)(((uint64_t)sampleRate << 16) / 48000);
	pendingClipFrames = numFrames;
	__dmb();
	clipModeRequest = true;
	while (clipModeRequest) {
		tuh_task();
		tight_loop_contents();
	}
}

static void streamClipFile(const char *path, uint32_t seq, int clipIndex)
{
	if (f_open(&wavFile, path, FA_READ) != FR_OK) return;
	WavFormat fmt;
	if (!parseWav(&wavFile, fmt)) {
		f_close(&wavFile);
		return;
	}
	int32_t numFrames = (int32_t)(fmt.dataBytes / fmt.blockAlign);
	if (numFrames <= 0 ||
	    f_lseek(&wavFile, fmt.dataOffset) != FR_OK) {
		f_close(&wavFile);
		return;
	}

	lastPlayedClip = clipIndex;
	uint32_t total = (uint32_t)numFrames * fmt.blockAlign;
	waitClipMode(ClipMode::Play, fmt.channels, fmt.sampleRate, numFrames);

	while (tuh_msc_mounted(1)) {
		tuh_task();
		if (!clipKeepPlaying || clipRequestSeq != seq) break;
		if (ringReadPos >= total) break;

		uint32_t wp = ringWritePos;
		bool room = (int32_t)(wp - ringReadPos) <= (int32_t)(kRingSize - kIoChunk);
		if (wp >= total || !room) continue;

		UINT n = ((total - wp) < kIoChunk) ? (UINT)(total - wp) : (UINT)kIoChunk;
		UINT br = 0;
		if (f_read(&wavFile, ringBuf + (wp & kRingMask), n, &br) != FR_OK || br != n)
			break;
		__dmb();
		ringWritePos = wp + n;
	}

	waitClipMode(ClipMode::Idle);
	f_close(&wavFile);
}

static void serviceClipRequest()
{
	uint32_t seq = clipRequestSeq;
	if (seq == handledClipSeq) return;
	handledClipSeq = seq;
	if (!clipKeepPlaying || clipCount <= 0) return;

	const char* names[kMaxClips];
	for (int i = 0; i < clipCount; i++) names[i] = clipNames[i];
	uint8_t digit = clipRequestDigit;
	if (digit > 9) digit = 9;
	int idx = trunk::pickClipIndex(names, clipCount, digit, lastPlayedClip, clipRngState);
	if (idx < 0) return;

	static char path[kClipNameLen + 2]; // keep off core 0's small stack
	snprintf(path, sizeof(path), "/%s", clipNames[idx]);
	streamClipFile(path, seq, idx);
}

static void unmountDrive()
{
	if (driveReady) f_unmount("");
	driveReady = false;
	driveAttempted = false;
	clipCount = 0;
	lastPlayedClip = -1;
	ringWritePos = 0;
	ringReadPos = 0;
}

//////////////////////////////////////////////////////////////////////////////

int main()
{
	set_sys_clock_khz(144000, true);
	sleep_ms(50);

	static TrunkLineCard card;
	TrunkLineCard::setCard(&card);
	card.EnableNormalisationProbe();

	multicore_launch_core1(TrunkLineCard::core1);
	sleep_ms(50);

	clipRngState ^= (uint32_t)time_us_32();

	tusb_rhport_init_t host_init = {
		.role = TUSB_ROLE_HOST,
		.speed = TUSB_SPEED_AUTO
	};
	tusb_init(BOARD_TUH_RHPORT, &host_init);

	while (1) {
		tuh_task();

		if (!tuh_msc_mounted(1)) {
			if (driveReady || driveAttempted) unmountDrive();
			continue;
		}

		if (!driveAttempted && tuh_msc_ready(1)) {
			driveAttempted = true;
			if (f_mount(&fatFs, "", 1) == FR_OK && rootIsReadable()) {
				scanRootClips();
				driveReady = true;
				clipRngState ^= (uint32_t)time_us_32();
			}
		}

		if (driveReady) serviceClipRequest();
	}
}

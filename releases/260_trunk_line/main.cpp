/*
 * TRUNK LINE - a telephone / phone-phreak card for the Music Thing Modular
 * Workshop Computer.
 *
 * Thin firmware adapter around trunk::Engine:
 *   - Core 0: TinyUSB host stack for an optional USB keyboard.
 *   - Core 1: ComputerCard audio engine at 48 kHz.
 *
 * Sound-only instrument: there is no line interface and it must never be
 * patched to a live PSTN line.
 */
#include "ComputerCard.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "tusb.h"
#include "trunk_engine.h"

#define MAX_REPORT 4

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

		trunk::Outputs out;
		engine.processSample(in, out);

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

int main()
{
	set_sys_clock_khz(144000, true);
	sleep_ms(50);

	static TrunkLineCard card;
	TrunkLineCard::setCard(&card);
	card.EnableNormalisationProbe();

	multicore_launch_core1(TrunkLineCard::core1);
	sleep_ms(50);

	tusb_rhport_init_t host_init = {
		.role = TUSB_ROLE_HOST,
		.speed = TUSB_SPEED_AUTO
	};
	tusb_init(BOARD_TUH_RHPORT, &host_init);

	while (1) {
		tuh_task();
	}
}

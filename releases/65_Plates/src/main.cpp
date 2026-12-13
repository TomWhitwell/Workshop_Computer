// Plates — six-model Plaits-inspired macro oscillator.
//
//   core 1: render 24-sample blocks into a stereo ring buffer
//   core 0: ComputerCard 48 kHz callback, read the ring, drive the DACs
//
// Play controls:
//   Main -> Harmonics
//   X    -> Timbre
//   Y    -> Morph
//   Switch Down -> next model
//   Switch Up   -> root note, fine tune, LPG decay
//
// Models (LED 0..5):
//   Waveshaping, 2-op FM, Swarm, Chords, Wavetable, Virtual Analog
//
// GPIO 0 is a scope output: high while core 1 applies the LPG and fades a block.

#include "ComputerCard.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdio.h"
#include "pico/stdlib.h"
#include "pico/time.h"

#ifdef PLATES_BENCH_MODE
#include "pico/stdio_usb.h"
#endif

#include "audio_ring.h"
#include "engines/macro_engine.h"
#include "engines/va_engine.h"
#include "engines/wavetable_engine.h"
#include "knob_gate.h"
#include "lpg.h"
#include "settings.h"
#include "sine_engine.h"
#include "telemetry.h"

#include <cstdio>

Telemetry g_telemetry;

namespace
{

constexpr uint32_t kScopePin = 0;
constexpr uint32_t kSampleRate = 48000;
constexpr uint32_t kBlockDeadlineUs =
	(AudioRing::kBlockSize * 1000000U) / kSampleRate;
constexpr uint32_t kStartupGraceSamples = kSampleRate / 10; // 100 ms

static_assert(kBlockDeadlineUs == 500,
              "24 samples at 48 kHz should be a 500 us block deadline");

AudioRing g_ring;
SineEngine g_engine;
VaEngine g_va;
WavetableEngine g_wt;
MacroEngine g_macro;

// Written by core 0 at control rate, read by core 1 at block rate. Aligned
// 32-bit accesses are atomic on the RP2040, so no lock is needed for these
// scalar values.
struct AudioParams
{
	volatile uint32_t note_q16 = 60u << 16;
	volatile uint32_t model = 0;
	volatile uint32_t harm = 64;
	volatile uint32_t timb = 64;
	volatile uint32_t morph = 64;
	volatile uint32_t decay_shift = 14;
	volatile uint32_t trigger_count = 0;
	volatile bool gate_connected = false;
};

AudioParams g_params;
volatile int32_t g_env_level = 0;

#ifdef PLATES_BENCH_MODE
// Prevent the optimiser from removing benchmark work whose output is not
// otherwise used.
volatile uint32_t g_bench_sink = 0;

constexpr uint32_t kBenchLedPin = 10; // LED 0

void BenchLedInit()
{
	gpio_init(kBenchLedPin);
	gpio_set_dir(kBenchLedPin, GPIO_OUT);
	gpio_put(kBenchLedPin, 0);
}

void BenchLed(bool on)
{
	gpio_put(kBenchLedPin, on ? 1 : 0);
}

// If the host opens the serial port after boot, the first table would be
// lost. Blink LED 0 while waiting, then keep reprinting the table below.
void WaitForUsb()
{
	for (int i = 0; i < 5000; ++i)
	{
		BenchLed((i / 250) & 1);
		sleep_ms(1);
		if (stdio_usb_connected())
		{
			break;
		}
	}
	BenchLed(false);
}

template <typename RenderFn>
void Bench(const char* name, int iterations, RenderFn render)
{
	int32_t out[AudioRing::kBlockSize] = {};
	int32_t aux[AudioRing::kBlockSize] = {};

	// Warm-up: fill caches, branch predictors and any lazy state.
	for (int i = 0; i < 64; ++i)
	{
		render(out, aux);
	}

	uint32_t checksum = 0;
	const uint32_t irq = save_and_disable_interrupts();
	const uint64_t start = time_us_64();
	for (int i = 0; i < iterations; ++i)
	{
		render(out, aux);
		// The memory clobber stops the compiler from deleting stores to the
		// parts of the block that the checksum does not read.
		__asm__ volatile("" ::: "memory");
		checksum += static_cast<uint32_t>(out[0]) ^
		            static_cast<uint32_t>(aux[0]);
	}
	const uint64_t elapsed = time_us_64() - start;
	restore_interrupts(irq);
	g_bench_sink = checksum;

	const uint64_t avg_x100 =
		(elapsed * 100ULL) / static_cast<uint64_t>(iterations);
	const uint64_t load_permille =
		(elapsed * 1000ULL) /
		(static_cast<uint64_t>(iterations) * kBlockDeadlineUs);

	printf("%-24s avg %lu.%02lu us  load %lu.%lu%%\n",
	       name,
	       static_cast<unsigned long>(avg_x100 / 100ULL),
	       static_cast<unsigned long>(avg_x100 % 100ULL),
	       static_cast<unsigned long>(load_permille / 10ULL),
	       static_cast<unsigned long>(load_permille % 10ULL));
}

void BenchMacro(const char* name, MacroEngine& engine, int zone,
                uint32_t inc, bool swept, int iterations)
{
	uint8_t h = 64, t = 64, m = 64;
	Bench(name, iterations, [&](int32_t* out, int32_t*) {
		if (swept)
		{
			h = static_cast<uint8_t>((h + 1) & 127);
			t = static_cast<uint8_t>((t + 3) & 127);
			m = static_cast<uint8_t>((m + 5) & 127);
		}
		engine.Render(zone, inc, h, t, m, out, AudioRing::kBlockSize);
	});
}

void RunBenchmarks()
{
	constexpr int kIterations = 8192;

	printf("\nPlates bench: clock %lu Hz, block %d samples, deadline %lu us\n",
	       static_cast<unsigned long>(clock_get_hz(clk_sys)),
	       AudioRing::kBlockSize,
	       static_cast<unsigned long>(kBlockDeadlineUs));

	g_engine.Init();

	g_engine.SetParams(440000, 900, 0);
	Bench("sine static OUT", kIterations,
	      [](int32_t* out, int32_t* aux) {
		      g_engine.Render(out, aux, AudioRing::kBlockSize);
	      });

	g_engine.SetParams(440000, 900, 600);
	Bench("sine static OUT+AUX", kIterations,
	      [](int32_t* out, int32_t* aux) {
		      g_engine.Render(out, aux, AudioRing::kBlockSize);
	      });

	uint32_t freq = 55000;
	Bench("sine swept OUT+AUX", kIterations,
	      [&](int32_t* out, int32_t* aux) {
		      freq += 137;
		      if (freq > 1760000) freq = 55000;
		      g_engine.SetParams(freq, 900, 600);
		      g_engine.Render(out, aux, AudioRing::kBlockSize);
	      });

	// Phase 0.2: fixed-point Virtual Analog engine.
	constexpr int kVaIterations = 2048;
	g_va.Init();
	const uint32_t a4 = VaEngine::IncOfNote(69 << 16);
	const uint32_t c2 = VaEngine::IncOfNote(36 << 16);
	const uint32_t c7 = VaEngine::IncOfNote(96 << 16);

	Bench("va A4 OUT", kVaIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_va.Render(a4, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize, true, false);
	      });

	Bench("va A4 OUT+AUX", kVaIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_va.Render(a4, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize, true, true);
	      });

	uint8_t h = 0, t = 0, m = 0;
	Bench("va A4 swept OUT+AUX", kVaIterations,
	      [&](int32_t* out, int32_t* aux) {
		      h = static_cast<uint8_t>((h + 1) & 127);
		      t = static_cast<uint8_t>((t + 3) & 127);
		      m = static_cast<uint8_t>((m + 5) & 127);
		      g_va.Render(a4, h, t, m, out, aux,
		                  AudioRing::kBlockSize, true, true);
	      });

	Bench("va C2 OUT+AUX", kVaIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_va.Render(c2, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize, true, true);
	      });

	Bench("va C7 OUT+AUX", kVaIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_va.Render(c7, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize, true, true);
	      });

	// Phase 0.3: fixed-point Wavetable engine.
	constexpr int kWtIterations = 2048;
	g_wt.Init();
	Bench("wt A4", kWtIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_wt.Render(a4, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize);
	      });
	uint8_t wh = 0, wt = 0, wm = 0;
	Bench("wt A4 swept", kWtIterations,
	      [&](int32_t* out, int32_t* aux) {
		      wh = static_cast<uint8_t>((wh + 1) & 127);
		      wt = static_cast<uint8_t>((wt + 3) & 127);
		      wm = static_cast<uint8_t>((wm + 5) & 127);
		      g_wt.Render(a4, wh, wt, wm, out, aux,
		                  AudioRing::kBlockSize);
	      });
	Bench("wt C2", kWtIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_wt.Render(c2, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize);
	      });
	Bench("wt C7", kWtIterations,
	      [&](int32_t* out, int32_t* aux) {
		      g_wt.Render(c7, 64, 64, 64, out, aux,
		                  AudioRing::kBlockSize);
	      });

	// Plates v1 six synth models through the vendored macro layer.
	// Zones: 0 WSH, 1 FM, 2 SWARM, 3 CHORD, 4 WAVETABLE, 5 VA.
	constexpr int kMacroIterations = 1024;

	g_macro.Init();
	BenchMacro("wsh A4", g_macro, 0, a4, false, kMacroIterations);
	BenchMacro("wsh C7", g_macro, 0, c7, false, kMacroIterations);

	g_macro.Init();
	BenchMacro("fm A4", g_macro, 1, a4, false, kMacroIterations);
	BenchMacro("fm C7", g_macro, 1, c7, false, kMacroIterations);

	g_macro.Init();
	BenchMacro("swarm A4", g_macro, 2, a4, false, kMacroIterations);
	BenchMacro("swarm C7", g_macro, 2, c7, false, kMacroIterations);

	g_macro.Init();
	BenchMacro("chords A4", g_macro, 3, a4, false, kMacroIterations);
	BenchMacro("chords C7", g_macro, 3, c7, false, kMacroIterations);

	g_macro.Init();
	BenchMacro("wavetable A4", g_macro, 4, a4, false, kMacroIterations);
	BenchMacro("wavetable C7", g_macro, 4, c7, false, kMacroIterations);

	g_macro.Init();
	BenchMacro("va A4", g_macro, 5, a4, false, kMacroIterations);
	BenchMacro("va C7", g_macro, 5, c7, false, kMacroIterations);

	stdio_flush();
}
#endif

#ifndef PLATES_BENCH_MODE
void __not_in_flash_func(core1_entry)()
{
	Lpg lpg_out;
	Lpg lpg_aux;
	lpg_out.Init();
	lpg_aux.Init();

	uint32_t last_model = g_params.model;
	uint32_t pending_model = last_model;
	bool switching = false;
	int32_t fade = 32768;
	uint32_t last_trigger_count = g_params.trigger_count;

	while (true)
	{
		while (!g_ring.HasSpace())
		{
			tight_loop_contents();
		}

		const uint32_t requested = g_params.model;
		if (!switching && requested != last_model)
		{
			switching = true;
			pending_model = requested;
		}
		if (switching)
		{
			fade -= 4096;
			if (fade <= 0)
			{
				fade = 0;
				g_macro.Init();
				lpg_out.Init();
				lpg_aux.Init();
				last_model = pending_model;
				switching = false;
			}
		}
		else if (fade < 32768)
		{
			fade += 4096;
			if (fade > 32768) fade = 32768;
		}

		const bool open = !g_params.gate_connected;
		const int decay_shift = static_cast<int>(g_params.decay_shift);
		lpg_out.SetOpen(open);
		lpg_aux.SetOpen(open);
		lpg_out.SetDecayShift(decay_shift);
		lpg_aux.SetDecayShift(decay_shift);
		const uint32_t trigger_count = g_params.trigger_count;
		if (trigger_count != last_trigger_count)
		{
			last_trigger_count = trigger_count;
			lpg_out.Trigger();
			lpg_aux.Trigger();
		}

		const uint32_t inc = VaEngine::IncOfNote(
			static_cast<int32_t>(g_params.note_q16));
		const uint8_t h = static_cast<uint8_t>(g_params.harm);
		const uint8_t t = static_cast<uint8_t>(g_params.timb);
		const uint8_t m = static_cast<uint8_t>(g_params.morph);

		int32_t out[AudioRing::kBlockSize] = {};
		int32_t aux[AudioRing::kBlockSize] = {};
		g_macro.RenderStereo(static_cast<int>(last_model), inc, h, t, m, out, aux,
		                     AudioRing::kBlockSize);

		AudioRing::Block* block = g_ring.WriteBlock();

		const uint32_t start = time_us_32();
		gpio_put(kScopePin, 1);
		for (int i = 0; i < AudioRing::kBlockSize; ++i)
		{
			// The macro engines output Q15; the ComputerCard DAC is 12-bit.
			// Apply the model-switch fade in the same scale.
			const int32_t o = lpg_out.Process(out[i]) >> 4;
			const int32_t a = lpg_aux.Process(aux[i]) >> 4;
			block->out[i] = (o * fade) >> 15;
			block->aux[i] = (a * fade) >> 15;
		}
		__dmb(); // keep the scope high time honest about completed stores
		gpio_put(kScopePin, 0);
		const uint32_t elapsed = time_us_32() - start;

		g_env_level = lpg_out.Env();
		g_ring.PublishWrite();

		g_telemetry.block_us_last = elapsed;
		if (elapsed > g_telemetry.block_us_max)
		{
			g_telemetry.block_us_max = elapsed;
		}
		if (elapsed > kBlockDeadlineUs)
		{
			g_telemetry.overruns = g_telemetry.overruns + 1;
		}
		g_telemetry.blocks_rendered = g_telemetry.blocks_rendered + 1;
	}
}
#endif // !PLATES_BENCH_MODE

class PlatesCard : public ComputerCard
{
public:
	PlatesCard()
	{
		PlatesSettings stored;
		settings_loaded_ = store_.Load(stored);
		if (settings_loaded_)
		{
			root_note_ = stored.root_note;
			fine_q16_ = stored.fine_q16;
			decay_shift_ = stored.decay_shift;
			model_ = stored.model;
		}

		// Publish the loaded state before core 1 starts.
		int32_t note_q16 = (root_note_ << 16) + fine_q16_;
		if (note_q16 < 0) note_q16 = 0;
		if (note_q16 > (127 << 16)) note_q16 = 127 << 16;
		g_params.model = model_;
		g_params.note_q16 = static_cast<uint32_t>(note_q16);
		g_params.decay_shift = decay_shift_;
	}

	virtual void ProcessSample() override
	{
		const uint32_t start = time_us_32();

		// Pulse edges are one sample wide; detect them here, not in the
		// 64-sample control loop.
		if (PulseIn1RisingEdge())
		{
			++g_params.trigger_count;
		}
		if (PulseIn2RisingEdge())
		{
			model_ = (model_ + 1) % 6;
			settings_dirty_ = true;
			save_countdown_ = 500;
		}

		int32_t out = 0;
		int32_t aux = 0;
		if (!reader_.Next(g_ring, out, aux))
		{
			// Ignore the expected startup underruns while core 1 fills the
			// first blocks.
			if (sample_counter_ >= kStartupGraceSamples)
			{
				g_telemetry.underruns = g_telemetry.underruns + 1;
			}
		}

		out = (out * save_fade_) >> 15;
		aux = (aux * save_fade_) >> 15;
		AudioOut1(Clamp12(out));
		AudioOut2(Clamp12(aux));

		// Control-rate work: knobs, switch, LEDs. 64 samples is 1.33 ms.
		if ((sample_counter_ & 63U) == 0U)
		{
			UpdateControls();
			UpdateLeds();
			UpdateCV();
			MaybeSaveSettings();
		}
		++sample_counter_;

		const uint32_t elapsed = time_us_32() - start;
		g_telemetry.core0_us_last = elapsed;
		if (elapsed > g_telemetry.core0_us_max)
		{
			g_telemetry.core0_us_max = elapsed;
		}

#ifdef PLATES_SERIAL_TELEMETRY
		// Diagnostic only. Printing from the audio callback can take longer
		// than one sample and may glitch the audio; enable with
		// -DPLATES_SERIAL_TELEMETRY=ON only while bench-testing.
		static uint32_t last_print_us = 0;
		const uint32_t now = time_us_32();
		if (now - last_print_us >= 1000000U)
		{
			last_print_us = now;
			printf("blk_us last=%lu max=%lu over=%lu under=%lu blocks=%lu "
			       "core0_us last=%lu max=%lu\n",
			       static_cast<unsigned long>(g_telemetry.block_us_last),
			       static_cast<unsigned long>(g_telemetry.block_us_max),
			       static_cast<unsigned long>(g_telemetry.overruns),
			       static_cast<unsigned long>(g_telemetry.underruns),
			       static_cast<unsigned long>(g_telemetry.blocks_rendered),
			       static_cast<unsigned long>(g_telemetry.core0_us_last),
			       static_cast<unsigned long>(g_telemetry.core0_us_max));
		}
#endif
	}

private:
	static int16_t Clamp12(int32_t value)
	{
		if (value < -2048) return -2048;
		if (value > 2047) return 2047;
		return static_cast<int16_t>(value);
	}

	void ArmSettings(uint16_t main, uint16_t x, uint16_t y)
	{
		main_gate_.Arm(main);
		x_gate_.Arm(x);
		y_gate_.Arm(y);
	}

	void ArmPlay(uint16_t main, uint16_t x, uint16_t y)
	{
		main_gate_.Arm(main);
		x_gate_.Arm(x);
		y_gate_.Arm(y);
	}

	void UpdateControls()
	{
		const int32_t main = KnobVal(Knob::Main);
		const int32_t x = KnobVal(Knob::X);
		const int32_t y = KnobVal(Knob::Y);
		const Switch sw = SwitchVal();

		const int32_t old_root = root_note_;
		const int32_t old_fine = fine_q16_;
		const int32_t old_decay = decay_shift_;
		const uint32_t old_model = model_;

		const bool settings_now = (sw == Switch::Up);
		const uint16_t main_k = static_cast<uint16_t>(main);
		const uint16_t x_k = static_cast<uint16_t>(x);
		const uint16_t y_k = static_cast<uint16_t>(y);

		if (first_update_)
		{
			// H/T/M are not persisted: start from the physical knobs.
			harm_ = (main * 127) / 4095;
			timb_ = (x * 127) / 4095;
			morph_ = (y * 127) / 4095;

			// If there are no saved settings, initialize root/fine/decay
			// from the knobs too.
			if (!settings_loaded_)
			{
				root_note_ = 24 + (main * 72) / 4095;
				const int32_t cents = (x - 2048) * 100 / 4096;
				fine_q16_ = cents * 65536 / 100;
				decay_shift_ = 10 + (y * 6) / 4095;
			}

			// Loaded settings are protected by the first-move gate. With no
			// saved settings, the knobs define the initial values directly.
			if (settings_now && settings_loaded_)
			{
				ArmSettings(main_k, x_k, y_k);
			}
			settings_ = settings_now;
			first_update_ = false;
		}
		else if (settings_now != settings_)
		{
			if (settings_now) ArmSettings(main_k, x_k, y_k);
			else ArmPlay(main_k, x_k, y_k);
			settings_ = settings_now;
		}

		if (sw == Switch::Down && last_switch_ != Switch::Down)
		{
			model_ = (model_ + 1) % 6;
		}
		last_switch_ = sw;

		if (settings_)
		{
			// Main = root note, X = fine tune, Y = LPG decay.
			if (main_gate_.Allows(main_k))
			{
				root_note_ = 24 + (main * 72) / 4095;
			}
			if (x_gate_.Allows(x_k))
			{
				const int32_t cents = (x - 2048) * 100 / 4096;
				fine_q16_ = cents * 65536 / 100;
			}
			if (y_gate_.Allows(y_k))
			{
				decay_shift_ = 10 + (y * 6) / 4095;
			}
		}
		else
		{
			if (main_gate_.Allows(main_k))
			{
				harm_ = (main * 127) / 4095;
			}
			if (x_gate_.Allows(x_k))
			{
				timb_ = (x * 127) / 4095;
			}
			if (y_gate_.Allows(y_k))
			{
				morph_ = (y * 127) / 4095;
			}
		}

		if (root_note_ != old_root || fine_q16_ != old_fine ||
		    decay_shift_ != old_decay || model_ != old_model)
		{
			settings_dirty_ = true;
			save_countdown_ = 500; // ~0.7 s at the 64-sample control rate
		}

		int32_t harm = static_cast<int32_t>(harm_) + AudioIn1() / 32;
		if (harm < 0) harm = 0;
		if (harm > 127) harm = 127;

		int32_t timb = static_cast<int32_t>(timb_) + CVIn2() / 32;
		if (timb < 0) timb = 0;
		if (timb > 127) timb = 127;

		int32_t morph = static_cast<int32_t>(morph_) + AudioIn2() / 32;
		if (morph < 0) morph = 0;
		if (morph > 127) morph = 127;

		int32_t note_q16 = (root_note_ << 16) + CVIn1() * 2304 + fine_q16_;
		if (note_q16 < 0) note_q16 = 0;
		if (note_q16 > (127 << 16)) note_q16 = 127 << 16;

		g_params.note_q16 = static_cast<uint32_t>(note_q16);
		g_params.model = model_;
		g_params.harm = static_cast<uint32_t>(harm);
		g_params.timb = static_cast<uint32_t>(timb);
		g_params.morph = static_cast<uint32_t>(morph);
		g_params.decay_shift = decay_shift_;
		g_params.gate_connected = Connected(Input::Pulse1);
	}

	void UpdateLeds()
	{
		if (settings_)
		{
			const int32_t level = (root_note_ - 24) * 6 / 72;
			for (int i = 0; i < 6; ++i)
			{
				LedOn(i, i <= level);
			}
		}
		else
		{
			for (int i = 0; i < 6; ++i)
			{
				LedOn(i, i == static_cast<int>(model_));
			}
		}
	}

	void UpdateCV()
	{
		CVOut1(static_cast<int16_t>(g_env_level >> 4));
		CVOut2MIDINote(static_cast<uint8_t>(g_params.note_q16 >> 16));
		PulseOut1(g_env_level > 1000);
	}

	void MaybeSaveSettings()
	{
		if (save_pending_)
		{
			if (save_fade_ > 0)
			{
				save_fade_ -= 8192;
				if (save_fade_ < 0) save_fade_ = 0;
				return;
			}

			PlatesSettings out = {};
			out.root_note = static_cast<uint8_t>(root_note_);
			out.model = static_cast<uint8_t>(model_);
			out.fine_q16 = fine_q16_;
			out.decay_shift = static_cast<uint8_t>(decay_shift_);
			store_.Save(out);
			settings_dirty_ = false;
			save_pending_ = false;
			return;
		}

		if (save_fade_ < 32768)
		{
			save_fade_ += 8192;
			if (save_fade_ > 32768) save_fade_ = 32768;
		}

		if (!settings_dirty_)
		{
			return;
		}
		if (save_countdown_ > 0)
		{
			--save_countdown_;
			return;
		}

		save_pending_ = true;
	}

	AudioRingReader reader_;
	uint32_t sample_counter_ = 0;
	Switch last_switch_ = Switch::Middle;
	uint32_t model_ = 0;
	int32_t root_note_ = 60;
	int32_t fine_q16_ = 0;
	int32_t decay_shift_ = 14;
	uint32_t harm_ = 64;
	uint32_t timb_ = 64;
	uint32_t morph_ = 64;
	bool settings_ = false;

	SettingsStore store_;
	bool settings_loaded_ = false;
	bool first_update_ = true;
	bool settings_dirty_ = false;
	uint32_t save_countdown_ = 0;
	int32_t save_fade_ = 32768;
	bool save_pending_ = false;

	plates::KnobGate main_gate_;
	plates::KnobGate x_gate_;
	plates::KnobGate y_gate_;
};

} // namespace

int main()
{
#if PLATES_CLOCK_KHZ >= 240000
	vreg_set_voltage(VREG_VOLTAGE_1_25);
#elif PLATES_CLOCK_KHZ >= 192000
	vreg_set_voltage(VREG_VOLTAGE_1_15);
#endif
	set_sys_clock_khz(PLATES_CLOCK_KHZ, true);

#if defined(PLATES_SERIAL_TELEMETRY) || defined(PLATES_BENCH_MODE)
	stdio_init_all();
#endif

#ifdef PLATES_BENCH_MODE
	BenchLedInit();
	WaitForUsb();

	while (true)
	{
		BenchLed(true);
		RunBenchmarks();
		BenchLed(false);

		// Keep the card alive and make it obvious the firmware is running
		// even if the serial port is opened late. The table is reprinted
		// every two seconds.
		for (int i = 0; i < 20; ++i)
		{
			BenchLed((i & 1) != 0);
			sleep_ms(100);
		}
	}
#else
	g_telemetry.block_deadline_us = kBlockDeadlineUs;
	g_ring.Init();

	// Allocate and initialise the macro voice before core 1 starts.
	g_macro.Init();

	static PlatesCard card;
	card.EnableNormalisationProbe();

	gpio_init(kScopePin);
	gpio_set_dir(kScopePin, GPIO_OUT);
	gpio_put(kScopePin, 0);

	multicore_launch_core1(core1_entry);
	card.Run();
#endif

	return 0;
}

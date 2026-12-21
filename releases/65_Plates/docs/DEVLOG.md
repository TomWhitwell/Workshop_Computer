# Plates — development log

## 2026-12-06 — Phase 0.1 skeleton

- Created the `releases/plates` workspace.
- Locked the plan: fixed-point, mono, 48 kHz, stock RP2040, staged spike.
- Added the ComputerCard header and Pico SDK import from the existing cards.
- Implemented a dual-core stereo ring buffer:
  - core 1 renders 24-sample blocks;
  - core 0 consumes one sample per 48 kHz callback.
- Added a fixed-point sine test engine.
- Added block/render telemetry, GPIO 0 scope output, LED headroom/overrun/underrun indicators, and switch-down latch reset.
- Added optional USB serial telemetry (off by default).
- Added a no-scope benchmark firmware (`-DPLATES_BENCH_MODE=ON`) that runs
  the engine on core 0 with interrupts disabled and prints average block time
  and CPU load over 8192 blocks.
- Built successfully at 144 MHz and 192 MHz:
  - normal firmware: flash ~89 KB, RAM ~91 KB with `copy_to_ram`;
  - bench firmware: flash ~36 KB, RAM ~40 KB.

### Hardware result, 2026-12-06

- The 192 MHz bench did not boot on the first test Computer.
- The 144 MHz bench booted and produced serial output.
- Sine results at 144 MHz:
  - static OUT: 4.81 µs / 0.9 % of the 500 µs block;
  - static OUT+AUX: 4.82 µs / 0.9 %;
  - swept OUT+AUX: 6.19 µs / 1.2 %.
- Decision: 144 MHz is the safe baseline. 192 MHz is opt-in only for a
  Computer proven to boot there.

### Phase 0.2 VA port

- Added `src/engines/va_engine.{h,cpp}`, adapted from the DMDaudio fixed-point
  VA engine (MIT) and Plaits (MIT).
- Added a host smoke test (`tools/host_test/va_test.cpp`).
- Host result at A4, H/T/M 64:
  - OUT fundamental 440.0 Hz;
  - OUT peak 28,945, AUX peak 26,871 (Q15);
  - small DC offsets;
  - stereo test file `va_a4.wav`.
- Added VA cases to the bench firmware: A4 OUT, A4 OUT+AUX, A4 H/T/M swept,
  C2 OUT+AUX, C7 OUT+AUX.

### First VA hardware numbers, 2026-12-06 (144 MHz)

- A4 OUT: 136.77 µs / 27.3 %
- A4 OUT+AUX: 243.14 µs / 48.6 %
- A4 swept OUT+AUX: 260.14 µs / 52.0 %
- C2 OUT+AUX: 236.61 µs / 47.3 %
- C7 OUT+AUX: 272.44 µs / 54.4 %

AUX roughly doubles the cost. This is above the 35 % gate with AUX, but
OUT-only is 27.3 %. The 64-bit `fmac1` fallback was the obvious suspect.

### Fast `fmac1`

- Added `src/engines/fixed_math.h` with a 32x32 high-multiply version of
  `fmac1`, using 16x16 products instead of the 64-bit software helper.
- Added `tools/host_test/fmac_test.cpp`: 5,000,000 random pairs plus edge
  cases match the reference exactly.
- The VA host WAV is byte-identical before and after the change.
- Hardware result with the fast `fmac1`: no measurable improvement.
  - A4 OUT: 137.37 µs / 27.4 %
  - A4 OUT+AUX: 244.26 µs / 48.8 %
  - A4 swept: 257.36 µs / 51.4 %
  - C2: 237.26 µs / 47.4 %
  - C7: 275.50 µs / 55.1 %
- Conclusion: `fmac1` is not the bottleneck. The cost is in the
  oscillator edge/sync logic, branches and divisions.

### Gate conclusion

- AUX roughly doubles VA cost.
- Mono VA is 27.4 %; VA + AUX is 48.8–55.1 %.
- A mono 6-model cheap-engine card is the maximum that fits at 144 MHz:
  VA, Waveshaping, 2-op FM, Kick, Noise, Grain (or Swarm).
- Wavetable, Chords, Modal, String and 6-op are not viable at 144 MHz.
- A full 8-model Plaits experience is not supported by this hardware.

### Correction: 192 MHz works

The earlier “192 MHz does not boot” conclusion was wrong. The first 192 MHz
bench printed only once and the serial port was opened late, so it looked dead.
With the repeat/LED fix, it boots and runs.

192 MHz VA results:

- A4 OUT: 103.03 µs / 20.6 %
- A4 OUT+AUX: 183.19 µs / 36.6 %
- A4 swept OUT+AUX: 193.02 µs / 38.6 %
- C2 OUT+AUX: 177.94 µs / 35.5 %
- C7 OUT+AUX: 206.62 µs / 41.3 %

This moves the project from “stop” back to “mono six-model taster is feasible,
AUX for cheap models is feasible, heavy models still unlikely”.

### 240 MHz experiment

- Added 240 MHz support (`VREG_VOLTAGE_1_25`) and built
  `build-bench-240/plates.uf2`.
- The test Computer boots and runs it.
- Results:
  - sine static OUT: 2.87 µs / 0.5 %
  - sine static OUT+AUX: 2.88 µs / 0.5 %
  - sine swept OUT+AUX: 3.71 µs / 0.7 %
  - VA A4 OUT: 82.42 µs / 16.4 %
  - VA A4 OUT+AUX: 146.55 µs / 29.3 %
  - VA A4 swept OUT+AUX: 154.41 µs / 30.8 %
  - VA C2 OUT+AUX: 142.35 µs / 28.4 %
  - VA C7 OUT+AUX: 165.30 µs / 33.0 %
- This is back under the 35 % gate for VA with AUX. A mono-first 8-model card
  with one or two heavy models is plausible. AUX for cheap models; heavy models
  run mono.
- Remaining work before committing: benchmark one or two heavy engines, and run
  a 240 MHz stability test.

### Wavetable engine port

- Added `src/engines/wavetable_engine.{h,cpp}` and
  `src/engines/wavetable_tables.h` from the DMDaudio fixed-point port.
- Added `wt` cases to the bench: A4, A4 swept, C2, C7.
- Host test (`tools/host_test/wt_test.cpp`):
  - fundamental 440.0 Hz;
  - peak 26,759 after the 0.6 post gain;
  - `wt_a4.wav` written;
  - raw pre-gain peak ~44,599, as expected before Plaits' post gain/limiter.
- Hardware Wavetable at 240 MHz:
  - A4: 246.30 µs / 49.2 %
  - A4 swept: 247.63 µs / 49.5 %
  - C2: 246.04 µs / 49.2 %
  - C7: 246.43 µs / 49.2 %
- Wavetable is the heaviest engine measured so far, but it fits mono with about
  half of core 1 left. It is the first heavy engine to pass.
- Chords/String/Modal still need real measurements. 240 MHz still needs a
  longer stability test.

### Chords / String / Modal benchmark layer

- Vendored the DMDaudio `macro.c` layer as `src/engines/macro_port.c` with
  `MACRO_SEL = CHORD, STRING, MODAL` and `MACRO_MASK = 0x3100`.
- Added `MacroEngine` PIMPL wrapper (`macro_engine.*`) to avoid struct-name
  clashes with the standalone VA/Wavetable headers.
- Added bench cases for Chords, String and Modal (A4, swept, C2, C7).
- Host smoke test:
  - Chords peak 25,774;
  - String peak 6,026 (quiet before post gain);
  - Modal peak 24,439;
  - all non-silent and stable.
- 240 MHz hardware results:
  - Chords: 41.3–46.5 % mono — **fits**.
  - String: 67.7–71.4 % mono — **marginal**, v2/optimisation.
  - Modal: 162.2–195.5 % — **fails** at 48 kHz.
- Wavetable (49.2–49.5 %) and Chords (41.3–46.5 %) can both live in the card
  because only one engine runs at a time. AUX on cheap models; heavy mono.

### Final limit: XIP at 240 MHz crashes

The full candidate set (WSH, FM, NOISE, BD, GRAIN, SWARM, CHORD, WAVETABLE)
is too large for `copy_to_ram`:
- RAM with the full set: ~225 KB static, plus heap/stack.
- The XIP build at 240 MHz crashes on the test Computer.

The earlier 240 MHz `copy_to_ram` benches worked because they contained fewer
engines. The platform limit is therefore not just CPU: it is the combination of
240 MHz, the engine code size and the RP2040's RAM/flash arrangement.

At 192 MHz XIP the heavy engines would be slower; Wavetable/Chords might still
fit, but the card would be fragile and still lose String/Modal.

### Playable six-model spike

- Reduced scope to six synth models: WSH, FM, SWARM, CHORD, WAVETABLE, VA.
- `MACRO_SEL`/`MACRO_MASK` updated accordingly (mask `0xF03`).
- Added `src/lpg.h`: a minimal fixed-point 2-pole low-pass gate with a
  decaying envelope. It is a stand-in for the full Plaits LPG.
- Added shared audio parameters and a macro-engine audio path on core 1.
- Added pitch (`CV In 1`, 0 V = C4), timbre CV (`CV In 2`), trigger
  (`Pulse In 1`), root/fine/LPG settings (`Switch Up`), and model select
  (`Switch Down`).
- Audio Out 1/2 both carry the mono output for now; CV Out 1 = LPG envelope,
  CV Out 2 = pitch, Pulse Out 1 = gate.
- Build result at 240 MHz `copy_to_ram`: flash 180 KB, RAM 182 KB before the
  macro-engine heap (~15 KB) and stack. It fits.
- Host smoke test: all six engines produce sound (WSH, FM, SWARM, CHORDS,
  WAVETABLE, VA).
- Hardware validation pending.

### v1.0 Beta finalization

- Added `macro_render_stereo` and `MacroEngine::RenderStereo`. Host test:
  stereo OUT/AUX match the mono render at mix 0/127 exactly for all six models.
- Two LPG instances now process OUT and AUX independently; Audio Out 2 is real
  AUX, not a duplicate.
- Added `settings.{h,cpp}`: root note, fine tune, LPG decay and last model are
  stored in the last flash sector with magic/CRC. Save is debounced (~0.7 s)
  and fades the audio out/in around the flash write.
- Added click-free model switching: fade out over 8 blocks, reset the macro
  voice/LPG, fade in.
- Ring buffer increased to 16 blocks (8 ms) to cover the flash save.
- Added `info.yaml`, `docs/MODELS.md`, final README and metadata.
- Build: 240 MHz `copy_to_ram`, 180 KB flash, 185 KB RAM before heap/stack.
  192 MHz fallback builds identically.

### Release

240 MHz hardware validation passed: all six models, AUX, settings persistence,
model switching and normal play are working. The 192 MHz fallback is built.
Prebuilt UF2s are in `uf2/`. This is v1.0.

### v1.1: audio-input modulation

- CV In 2 still adds to Timbre.
- Audio In 1 now adds to Harmonics (`AudioIn1()/32`, about +/-50 %).
- Audio In 2 now adds to Morph (`AudioIn2()/32`).
- Clamped to 0..127; control-rate update (1.33 ms). This is for LFOs,
  envelopes and sequencers, not true audio-rate FM.
- No engine, clock, LPG or output changes.
- Metadata/docs updated to v1.1 Beta. Hardware check of the new inputs
  pending; rebuild both UF2s.

### v1.1 trigger fix

- `PulseIn1RisingEdge()` is true for only one audio sample, but the trigger
  check lived in the 64-sample control loop, so it missed almost every pulse.
- Moved edge detection to `ProcessSample()` (every sample) and replaced the
  shared trigger bool with a `trigger_count` counter; core 1 consumes new
  counts without a lost-trigger race.
- Rebuilt both UF2s and updated checksums. Pulse In 1 now triggers the LPG,
  CV Out 1 and Pulse Out 1.

### v1.1 LPG zero fix

- The Q15 envelope used `env -= env >> shift`; below `2^shift` the shift
  truncated to zero, leaving a large envelope floor. At shift 14 it stalled
  around 16,383, so CV Out 1 and Pulse Out 1 never went low.
- The envelope state is now Q24. The same shift decay runs at 24-bit precision,
  and a final floor (`env < 256` -> 0) makes it reach zero. `Env()` returns Q15
  for CV and the gate threshold.
- Increased the LPG cutoff range: the filter coefficient is now
  `512 + env` (clamped to 30,000) instead of `512 + env/2`. At full envelope
  the LPG is near-open instead of a ~3.5 kHz low-pass, so triggered notes are
  no longer noticeably quieter/darker than the open drone.
- Rebuilt both UF2s and updated checksums.

### v1.2: Pulse In 2 = next model

- Added per-sample `PulseIn2RisingEdge()` handling in `ProcessSample`.
- Each pulse advances `model_` and marks settings dirty; the existing
  model-switch fade handles the audio transition.
- Save is debounced, so a continuous clock does not repeatedly write flash.
- Pulse In 1 remains the LPG trigger; the two pulse inputs are independent.
- Metadata/docs updated; rebuilt both UF2s and checksums.

### v1.3: soft-takeover knobs

- Added `src/soft_takeover.h`, adapted from the 97_alloy card's MIT
  `SoftTakeover` helper.
- On Middle/Down -> Up, Main/X/Y wait until they cross the stored root/fine/
  decay values before changing them.
- On Up -> Middle/Down, they wait until they cross the stored H/T/M values.
- At startup, H/T/M initialize from the knobs. Root/fine/decay load from flash
  and are protected by pickup; if no settings exist, they initialize from the
  knobs.
- Modulation from CV/audio is still added on top of the base knob values.
- Rebuilt both UF2s and checksums.

### v1.4: first-move knobs replace soft takeover

- Soft takeover was too confusing in use; replaced with a `KnobGate` first-move
  gate.
- On a play/settings mode transition, each knob is ignored until it moves by
  more than 16 counts. Then its absolute position is applied immediately.
- No stored-value hunting; the first movement can jump.
- Startup behaviour is unchanged: H/T/M from knobs; root/fine/decay loaded or
  from knobs if no settings exist.
- Metadata/docs updated; rebuilt both UF2s and checksums.

### v1.4.0 release

- Promoted v1.4 to the first stable release. No DSP, control or audio-path
  behaviour changed.
- Corrected the documented model order and knob mapping to match the tested
  firmware: LED 0..5 are WSH, FM, SWARM, CHORD, WAVETABLE, VA; Main is
  Harmonics, X is Timbre and Y is Morph.
- Renamed the remaining spike-era source class and comments, archived the
  implementation plan, and updated the release metadata to 1.4.0/Released.
- Released a single 192 MHz firmware with no overclock. 144 MHz and 240 MHz
  remain source-build options; the 240 MHz build is not shipped.
- Framed Plates explicitly as a tribute to Plaits and Émilie Gillet's work,
  with the six engines documented as direct fixed-point ports.
- Added a host test for first-move `KnobGate`; made the stereo parity test fail
  with a non-zero exit code when a model mismatches.
- Rebuilt `uf2/plates.uf2` from the release source, regenerated
  `uf2/SHA256SUMS`, and verified the checksum.
- Host checks passed: fixed-point multiply vs 64-bit reference, knob gate, all
  six engine smoke tests, and mono/stereo OUT/AUX parity.

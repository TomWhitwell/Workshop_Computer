# Plates — Historical Implementation Plan

**Status:** Archived design record. Plates was released as v1.4.0 on
2026-12-13. The README and [`docs/MODELS.md`](docs/MODELS.md) are authoritative
for the shipped controls, model order and behaviour; this plan is retained to
document the original design process and decision gates.

The shipped card has six models (WSH, FM, SWARM, CHORD, WAVETABLE, VA), separate
OUT/AUX, a minimal fixed-point LPG, click-free switching, saved settings and
metadata/docs. The v1.4.0 release runs at 192 MHz with no overclock; 144 MHz and
240 MHz remain source-build options for development. v1.1 added control-rate CV
modulation from Audio In 1 to Harmonics and Audio In 2 to Morph, alongside CV
In 2 to Timbre. v1.2 added Pulse In 2 as a next-model advance. v1.3 tried
soft-takeover pickups; v1.4 replaced them with first-move knob gating. Flash
182 KB; RAM 186 KB before heap/stack. The 240 MHz build was also hardware
tested during development but is not part of the release.

A full Plaits LPG/vactrol port was deliberately not done; the minimal LPG is
part of the design. String and Modal are out; the full 24-model Plaits remains
out of reach.

For an exact Plaits experience, VCV Rack, a Beehive or used Plaits remain the
rational options. `10_twists` (Braids) and `30_cirpy_wavetable` remain the
existing Workshop alternatives.

**Working name:** Plates

**Target:** Music Thing Modular Workshop Computer (stock RP2040, no hardware mods)

**Goal:** A fixed-point, mono, 48 kHz macro oscillator that gives a representative Plaits experience on the Workshop Computer: the same three macro controls (Harmonics / Timbre / Morph), a banked model selector, an internal LPG/envelope, and dual outputs where the CPU allows. It is not a 1:1 Plaits clone and will not carry the Plaits name.

---

## 1. Locked decisions

| Decision | Choice |
|---|---|
| Project ambition | Representative Plaits experience, not a full 24-model clone |
| Approach | Staged feasibility spike first, then a bounded v1 card |
| Design philosophy | Faithful subset: H/T/M on the three knobs |
| CPU target | Stock Workshop Computer RP2040 only |
| Language | C++17, Pico SDK + ComputerCard |
| DSP | Fixed-point integer audio path, mono voice |
| Pitch input | CV In 1, 1 V/oct |
| Root note | 0 V = C4 by default; adjustable and saved |
| Settings | Switch Up enters settings/tune mode |
| Model selection | 6 LEDs = 6 models per bank; switch Down short = next model, long = next bank |
| Audio inputs | Unused in v1; reserved for possible extra CV in v2 |
| v1 model set | Decided after the spike, using the measured CPU budget |
| AUX output | Decided after the spike, using the measured AUX cost |
| Naming | “Plates”; do not use “Plaits” or “Mutable Instruments” in the product name |

---

## 2. Non-goals

These are deliberately out of scope for v1:

- All 24 Plaits models
- Polyphony
- The full Plaits CV modulation matrix and three attenuverters
- A display or web editor
- Bit-exact 16-bit Plaits audio
- 6-operator FM, Wave Terrain, String Machine, Speech, Particle
- CircuitPython
- RP2350 / Pico 2 hardware modification
- Any use of the Plaits or Mutable Instruments trademarks

The card may add these later if the platform proves capable, but the plan does not promise them.

---

## 3. Success criteria

### 3.1 Spike success

The spike passes if, at 144 MHz (the safe baseline; 192 MHz did not boot on the first test Computer):

- Core 1 block-render load is **≤ 50 %** with OUT+AUX and parameter sweeps.
- Core 0 audio-callback load is **≤ 30 %**.
- No underruns, clicks or dropouts over a 10-minute test.
- Pitch error is **≤ 5 cents** over five octaves after a V/Oct trim.
- Audio is clean enough that A/B against a Plaits/VCV reference is dominated by 12-bit DAC quantization and fixed-point rounding, not obvious artifacts.
- The design fits comfortably in 2 MB flash and 264 KB RAM, with room for 8 engines and their data.

If the spike fails, stop before building the full UI. The fallback is `10_twists` (Braids), `30_cirpy_wavetable`, VCV Rack, or a Beehive. This is a legitimate outcome.

### 3.2 v1 acceptance

- 6–8 models, each verified against a host-side reference before hardware testing.
- Every included model runs within the chosen CPU/output budget at 144 MHz.
- Model switching is click-free or nearly so.
- Settings (root note, fine tune, LPG decay, last model/bank) save and restore.
- All documented jacks behave as documented.
- A one-hour stability test passes.
- README, model reference, measurements and third-party notices are complete.

---

## 4. System architecture

### 4.1 Hardware constraints

- RP2040, dual Cortex-M0+, no FPU, 264 KB RAM.
- 48 kHz audio out via the ComputerCard SPI DAC, 12-bit signed output.
- 12-bit ADC inputs and CV inputs; 19-bit sigma-delta CV outputs.
- 3 knobs, one 3-position switch (Up / Middle / Down-momentary), 6 single-colour LEDs.
- 2 audio in, 2 audio out, 2 CV in, 2 CV out, 2 pulse in, 2 pulse out.
- Program cards are flash only; the RP2040 is on the Computer mainboard.

### 4.2 Dual-core split

The audio callback runs at 48 kHz and must return in about 20.8 µs. Rendering a 24-sample block inside one callback would take 24× too long, so the DSP runs ahead on the second core.

```
core 0 (ComputerCard audio callback, 48 kHz)
  - read next sample from ring buffer
  - send to Audio Out 1 / Audio Out 2
  - update knobs/CV at a reduced control rate
  - publish a parameter snapshot to core 1
  - handle switch, LEDs, settings
  - write settings to flash when idle

core 1 (DSP producer)
  - wait for a free block
  - copy the latest parameter snapshot
  - render 24 samples of the active engine into the ring buffer
  - publish the block
  - report block render time / overrun
```

- **Block size:** 24 samples = 0.5 ms.
- **Ring buffer:** 4 blocks = 2 ms latency. This is inaudible for a CV-controlled oscillator.
- **Parameter snapshot:** double-buffered struct with a sequence counter; core 0 writes, core 1 copies at block boundaries. No locks in the audio path.
- **Model changes:** fade out over a few milliseconds, reset the new engine, fade in. Do not reset mid-block.
- **Underrun handling:** repeat the last sample, latch an overrun flag, light a diagnostic LED. Never block the audio callback.

### 4.3 Why fixed point

Plaits is written in float for a 72 MHz Cortex-M4F with an FPU. The RP2040 has no FPU, and software float is roughly 20–30× slower per operation. Unchanged float Plaits needs far more than the available CPU. A fixed-point port is the only realistic path.

The plan uses the existing MIT-licensed fixed-point Plaits work as a reference:

- [DMDaudio/plaits-on-models](https://github.com/DMDaudio/plaits-on-models)
- [gdeo607/digi1_mods](https://github.com/gdeo607/digi1_mods)
- [aarongrando/jamesos-plaits](https://github.com/aarongrando/jamesos-plaits) for relative engine costs and reference methodology

These are references, not drop-in code: the DMDaudio code targets a ColdFire with EMAC assembly and 64-bit fallbacks. The RP2040 port must replace the hot-path MAC assembly with 32-bit-friendly C, avoid 64-bit arithmetic in the per-sample loops, and verify every engine against a reference.

---

## 5. Phase 0 — feasibility spike

The spike is the go/no-go. It is deliberately small, but it is not throwaway: if the larger project stops, the spike can ship as a simple one-engine macro oscillator.

### 5.1 Spike scope

- New minimal card in a `spike/` folder (or a `spike` build target).
- Engine: **Virtual Analog (Dual Wave)**, fixed point.
- Core 1 block render into the ring buffer; core 0 ComputerCard audio callback.
- CV In 1 → 1 V/oct; Main/X/Y → H/T/M; Pulse In 1 → trigger.
- Audio Out 1 → OUT; Audio Out 2 → AUX, switchable so both cases can be measured.
- CV Out 1 → LPG envelope; CV Out 2 → played pitch.
- LED 5 → CPU headroom; LED 4 → latched overrun.
- USB serial output for block time, CPU load, underruns and pitch error.
- No model banks, no settings persistence, no final UI. Those come after the gate.

### 5.2 Spike steps

1. **Skeleton and instrumentation**
   - CMake project, ComputerCard, ring buffer, sine-wave test.
   - GPIO toggled at block start/end for scope measurement.
   - Measure a null engine (audio path + ring buffer + UI, no DSP) to get fixed overhead.
   - Run at 144 MHz first. Treat 192 MHz as opt-in only if a Computer is proven to boot there.
2. **Virtual Analog engine**
   - Port/adapt the fixed-point VA engine.
   - Host-side test first: render WAVs and compare with a Plaits/VCV reference.
   - Then integrate on hardware.
3. **Measurements**
   - Core 1 block load with OUT only and OUT+AUX, knobs static and swept.
   - Core 0 callback load.
   - Pitch error at 0, +1, +2, +3, +4, +5 V.
   - Audio noise, DC offset, clipping, aliasing.
   - Flash/RAM usage.
   - 10-minute glitch test.
4. **Decision record**
   - Write `docs/MEASUREMENTS.md` with the numbers and the resulting model/AUX decision.
   - Write a short go/no-go note.

### 5.3 Spike deliverables

- A flashable spike UF2.
- `docs/MEASUREMENTS.md`.
- A decision note: go/no-go, predicted v1 model set, AUX mode.
- Host-side reference WAVs and analysis scripts under `tools/`.

---

## 6. Decision gate after the spike

The spike measures VA. We will not port 24 engines to find out what fits. Use the measured VA cost and the published relative engine costs to predict the rest.

### 6.1 Measurement definitions

- `C_null` = core 1 load with no DSP engine, as a fraction of the 500 µs block deadline.
- `C_va_out` = core 1 load with VA, OUT only, knobs swept.
- `C_va_aux` = core 1 load with VA, OUT+AUX, knobs swept.
- `C_va_engine = C_va_aux − C_null` (worst-case engine cost).
- `A = (C_va_aux − C_null) / (C_va_out − C_null)` = AUX cost multiplier.
- Predicted cost of engine `E`: `C_E = C_null + R_E × C_va_engine`, where `R_E` is the relative engine cost normalized to VA.

### 6.2 Relative cost table (for ranking only)

Normalized from the DMDaudio fixed-point whole-voice loop on a 250 MHz ColdFire. These are not absolute RP2040 predictions.

| Engine | `R_E` | Notes |
|---|---:|---|
| Virtual Analog | 1.00 | Baseline |
| Waveshaping | 0.71 | Cheap |
| 2-op FM | 0.71 | Cheap |
| Kick | 0.90 | Cheap |
| Swarm | 1.28 | Moderate |
| Phase Distortion | ~1.3 | Estimate; verify |
| Chords | 1.98 | Heavy |
| String | 2.12 | Heavy |
| Modal | 2.47 | Heaviest |
| Wavetable | 2.48 | Heaviest |

### 6.3 Gate rules

| `C_va_aux` at 144 MHz | Consequence |
|---|---|
| ≤ 15 % | Comfortable. 8 models including one heavy physical model; both outputs default |
| 15–25 % | 8 models, but heavy models are OUT-only or v2; both outputs for cheap models |
| 25–35 % | 6 cheap models only; no Modal/String in v1; mono default for heavy models |
| > 35 % | Stop. Not enough headroom for a musical 8-model card |

AUX rule:

| `A` | Consequence |
|---|---|
| ≤ 1.3 | Both outputs default |
| 1.3–1.8 | Both outputs for cheap models; mono for heavy models |
| > 1.8 | Mono default; AUX becomes a per-model option |

### 6.4 Model selection rule

Always include, if they pass the CPU gate:

1. Virtual Analog
2. Waveshaping
3. 2-op FM
4. Kick

Then include, in priority order, while predicted cost ≤ 50 % and the count is ≤ 8:

5. Wavetable
6. Chords
7. Swarm
8. String or Modal
9. Phase Distortion
10. Filtered Noise / Chiptune / Snare / Hi-hat

If fewer than 6 models fit, stop: the result would not be representative enough to justify the effort.

If both String and Modal fit, prefer String for v1 (slightly cheaper and more immediately playable) and keep Modal for v2. If only one heavy model fits, take String.

---

## 7. Phase 1 — v1 card

### 7.1 Model selection (as shipped)

- 6 LEDs = 6 models in one bank.
- The current model LED is lit.
- Down short = next model. Wrap around.
- Pulse In 2 = next model on each pulse.
- LED 0..5 = WSH, FM, SWARM, CHORD, WAVETABLE, VA.

### 7.2 Play mode (as shipped)

| Control | Function |
|---|---|
| Main | Harmonics |
| X | Timbre |
| Y | Morph |
| CV In 1 | 1 V/oct pitch |
| CV In 2 | Adds to Timbre |
| Audio In 1 | Adds to Harmonics at control rate |
| Audio In 2 | Adds to Morph at control rate |
| Pulse In 1 | Trigger |
| Pulse In 2 | Next model on each pulse |
| Audio Out 1 | OUT |
| Audio Out 2 | AUX |
| CV Out 1 | LPG envelope |
| CV Out 2 | Played pitch CV |
| Pulse Out 1 | Gate |

### 7.3 Settings mode (switch Up)

- Entering Up mode gates all knobs until their first move; the first movement may jump.
- Main = root note at 0 V (default C4).
- X = fine tune (cents).
- Y = LPG decay.
- LEDs show a bar graph of the knob currently being moved.
- Leaving Up mode saves the settings after a short idle delay.
- LPG colour and V/Oct trim are compile-time constants in v1; expose them later if needed.
- A hidden diagnostic mode (Up + Down held) shows CPU headroom and latched overrun.

### 7.4 Pitch handling

CV In 1 is a 12-bit signed value, approximately −2048…2047 over −6…+6 V.

For 1 V/oct:

```
note = root_note + (cv1 * 9) / 256 + fine_tune
```

Derivation: 4096 counts = 12 V; 12 semitones/V = 144 semitones over full scale; 144/4096 = 9/256. A +341-count input is about +1 V = +12 semitones.

- Default root note = C4 (MIDI 60).
- Clamp the note to the engine’s supported range.
- Apply a short slew/portamento only if needed; default is no glide.
- If CV In 1 is unpatched, play the root note (drone) or hold the last note. Use the normalisation probe or a threshold/hysteresis to detect “unpatched” reliably.
- Add a V/Oct trim constant in settings or source if tracking is off.

### 7.5 LPG and envelope

The Plaits voice-level LPG and decay envelope are not in the fixed-point engine code. They must be ported separately from Plaits’ `low_pass_gate.h` / `envelope.h`, or reimplemented as a stable fixed-point 2-pole LPG with a vactrol-like response.

Behaviour:

- Pulse In 1 rising edge triggers the decay envelope and, if no level CV, strikes the LPG.
- If neither trigger nor level CV is present, bypass the LPG so the oscillator can drone.
- If CV In 2 is assigned to Level for a model, the LPG follows level and the trigger acts as an accent.
- Percussive/physical engines that declare `already_enveloped` bypass the LPG, as in Plaits.
- Apply the per-engine post gain and limiter from Plaits.

### 7.6 Settings persistence

Save to a dedicated flash sector on the program card:

- root note
- fine tune
- LPG decay
- last model and bank
- AUX mode
- CV In 2 assignment, if it becomes configurable

Use a small struct with magic and CRC. Save only after a user change, with a short debounce. Do not save on every knob movement.

Flash writes stall XIP. If core 1 is executing from flash, pause it and fade the audio for the write, or keep the hot DSP code in RAM. The spike will measure which approach is needed.

---

## 8. DSP implementation notes

### 8.1 Fixed-point conventions

- Audio samples: signed 32-bit, Q15 or Q24 internally; final output scaled to the ComputerCard’s −2048…2047 range.
- Phase: 32-bit fraction of a cycle.
- Coefficients: Q31 or a mantissa/exponent pair, following the reference code.
- Avoid 64-bit multiplication in per-sample loops. Use 32-bit high-multiply helpers, shifts, and the RP2040 interpolator where useful.
- Keep hot loops in RAM with `__not_in_flash_func` or a linker section if XIP cache misses are measurable. Do not copy all engine code to RAM; 8 engines plus data will not fit.
- Put large constant tables in flash, not RAM.

### 8.2 Engine interface

Each engine gets a uniform wrapper:

```cpp
struct EngineParams {
    int32_t note_q8;     // MIDI note, Q8
    int32_t harmonics;   // 0..4095 or 0..127
    int32_t timbre;
    int32_t morph;
    int32_t accent;
    int trigger;         // low / rising / high / unpatched
};

class Engine {
public:
    virtual void Init() = 0;
    virtual void Reset() = 0;
    virtual void Render(const EngineParams& p,
                        int32_t* out,
                        int32_t* aux,
                        int n,
                        bool want_aux) = 0;
    virtual bool AlreadyEnveloped() const = 0;
};
```

- The voice wrapper handles parameter smoothing, trigger state, decay envelope, LPG, post gain, limiter and model switching.
- `want_aux` lets a heavy model skip AUX in mono mode without changing its DSP code.
- Engine parameter mapping is documented per model in `docs/MODELS.md`.

### 8.3 Host-side verification

Before hardware integration, build the fixed-point engines on macOS/Linux with a host test harness:

- Render the same note and H/T/M values as a Plaits/VCV reference.
- For deterministic engines, compare sample-aligned waveforms and spectra.
- For chaotic engines (Swarm, Particle), compare long-term 1/3-octave band levels.
- Target: no obvious artifacts; investigate any deterministic engine worse than about −40 dB RMS difference, excluding known chaotic/unstable cases.

This catches fixed-point porting bugs before they become hardware mysteries.

### 8.4 Wavetables and model data

- Use Plaits’ integrated wavetable data from `resources.cc` for the wavetable engine, not just the `30_cirpy_wavetable` WAV files. The WAVs are useful for comparison and for a simplified fallback, but the Plaits engine needs its specific tables and interpolation.
- Keep model data in flash. The 2 MB program card is enough for the v1 set; a 16 MB card is not required.
- Do not include 6-op FM banks, speech data or Wave Terrain data in v1.

---

## 9. Repository layout

```
releases/65_Plates/
  PLAN.md
  README.md
  info.yaml
  LICENSE
  THIRD_PARTY_NOTICES.md
  CMakeLists.txt
  pico_sdk_import.cmake
  ComputerCard.h
  src/
    main.cpp
    audio_ring.h
    params.h
    voice.cpp
    voice.h
    lpg.cpp
    lpg.h
    settings.cpp
    settings.h
    ui.cpp
    ui.h
    engines/
      engine.h
      va.cpp
      waveshaping.cpp
      fm2.cpp
      wavetable.cpp
      chords.cpp
      swarm.cpp
      kick.cpp
      string.cpp
    data/
      wavetables.h
  tools/
    host_test/
    analysis/
  docs/
    MODELS.md
    MEASUREMENTS.md
    DEVLOG.md
```

Phase 0 lives in a `spike/` subfolder or a separate spike target. If it passes, its working pieces are folded into `src/`.

---

## 10. Validation plan

### 10.1 Host tests

- Build the fixed-point engines on the host.
- Render reference WAVs for each engine at a grid of notes and H/T/M values.
- Compare with VCV Rack Macro Oscillator 2 or Plaits 1.2 reference renders.
- Store the results in `docs/MEASUREMENTS.md`.

### 10.2 Hardware tests

- CPU load per engine, OUT only and OUT+AUX, static and swept.
- Pitch accuracy over five octaves after trim.
- Trigger latency and jitter.
- Model switching clicks.
- Settings save/restore; no audio glitch during flash write.
- Input modes: trigger patched, CV In 2 patched, both, neither.
- Audio noise, DC offset, clipping, aliasing.
- One-hour stability test with all models and knob sweeps.

### 10.3 Acceptance thresholds

- Every v1 engine within its CPU budget at 144 MHz.
- No underruns in the one-hour test.
- Pitch error ≤ 5 cents over five octaves.
- Model switching click-free or nearly so.
- Settings survive power cycle.
- No audible fixed-point artifacts beyond the expected 12-bit DAC character.

---

## 11. Risks and mitigations

| Risk | Mitigation |
|---|---|
| Fixed-point port is slower than expected | Spike gate; dual-core block rendering; 144 MHz baseline; mono fallback; drop heavy models |
| Fixed-point port sounds wrong | Host-side A/B against Plaits/VCV before hardware; start from verified reference code |
| 12-bit audio is audibly inferior | Accept as a platform limitation; careful gain staging; A/B and document |
| UI becomes menu-heavy | Settings only on Up; 6 LEDs per bank; soft pickup; one-page model reference; no web editor in v1 |
| Model selection is cryptic | Blink-count bank indication; saved last model; model table in README |
| Flash write glitches audio | Pause core 1 with a fade, or keep hot DSP in RAM; save only after settings changes |
| Code/data does not fit | 2 MB flash / 264 KB RAM; keep tables in flash; per-engine compile flags; drop engines if needed |
| Scope creep to 24 models | Hard v1 cap of 8 models; everything else in a v2 backlog |
| Trademark/licence issue | Name “Plates”; include MIT notices for Plaits, stmlib and fixed-point ports; state that it is unofficial |

---

## 12. Effort and sequencing

This is a multi-week project, not a weekend. The spike is the smallest useful unit and is designed to tell you whether the multi-week part is worth starting.

1. **Phase 0: spike** — skeleton, ring buffer, VA engine, measurements, decision record.
2. **Phase 1: v1 card** — selected engines, UI, LPG/envelope, settings, model banks.
3. **Phase 2: validation and documentation** — host tests, hardware tests, README, model reference, measurements.
4. **Phase 3: optional v2** — Phase Distortion, Filtered Noise, Chiptune, Snare/Hi-hat, String Machine, Wave Terrain, 6-op FM, Formant, Additive, Particle, Speech, audio-input CV, web editor.

The first implementation task after approval is **Phase 0, step 1**: the skeleton, ring buffer, sine test and CPU instrumentation. Do not start with the full UI or eight engines.

---

## 13. v2 backlog

- Phase Distortion
- Filtered Noise
- Chiptune
- Snare
- Hi-hat
- String Machine
- Wave Terrain
- 6-operator FM
- Formant
- Additive
- Particle
- Speech
- Audio In 1/2 as extra CV
- CV In 2 assignment menu
- Web editor / model bank configuration
- Modal, if not in v1
- Polyphony (unlikely; do not promise)

---

## 14. Open items

- v1 model set and AUX mode are decided by the spike gate, not now.
- LPG colour and V/Oct trim are compile-time constants in v1; decide whether to expose them later.
- The card number is 65; the folder is `releases/65_Plates`.
- Audio inputs are unused in v1; revisit only if the CPU budget allows.

---

## 15. Approval

This plan is deliberately bounded. If the spike shows that even the cheapest engine cannot run comfortably at 144 MHz, the project stops before the UI and eight-engine work begin. If it passes, the v1 scope above is the maximum commitment; anything beyond it is v2.

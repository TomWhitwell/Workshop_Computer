# Plates — measurements and development history

This page records the bench work that shaped Plates. It is a historical lab
notebook, not a statement of current limitations or pending work. See the
[README](../README.md) for the released behaviour and build instructions.

## Can we just compare against other releases?

Partly, but not enough for the go/no-go gate.

Other Workshop cards are useful **existence proofs** and sanity checks:

- `10_twists` runs a fixed-point Braids port on the stock RP2040, with six
  selectable oscillator shapes and a web editor.
- `97_alloy` runs a fixed-point Warps-style cross-modulator and a 20-band
  vocoder, using both cores and a 240 MHz overclock for headroom.
- `63_Nibble` is an all-fixed-point, single-core card using about 8.3 % of RAM.
- `21_resonator` is a Rings-inspired physical-modelling card with substantial
  CV/pulse I/O.

They prove the platform can host fixed-point audio and complex control logic.
They do **not** give a comparable number for a Plaits engine, because the CPU
cost depends on the exact algorithm, compiler output, memory placement, clock
speed and whether both outputs are rendered. Comparing our card to a different
algorithm would only produce a false sense of safety.

The published fixed-point Plaits ports are more useful for **ranking** engines
(Modal, String, Wavetable and Chords are several times the cost of VA, FM and
Waveshaping), but the only way to know whether our port fits is to measure it
on the actual RP2040. That can be done entirely in software.

## No probe/scope: measure with the firmware

Build the benchmark firmware:

```sh
cmake -S . -B build-bench -DPLATES_CLOCK_KHZ=192000 -DPLATES_BENCH_MODE=ON
cmake --build build-bench -j
```

Flash `build-bench/plates.uf2` and open the USB serial port. It prints a table
such as:

```
Plates bench: clock 192000000 Hz, block 24 samples, deadline 500 us
sine static OUT          avg 0.42 us  load 0.08%
sine static OUT+AUX      avg 0.51 us  load 0.10%
sine swept OUT+AUX       avg 0.63 us  load 0.13%
```

The table is reprinted every two seconds, so opening the serial port late is
fine. LED 0 blinks while waiting for USB and as a heartbeat. If LED 0 never
blinks, the build is not running; try the 144 MHz build first.

The benchmark runs on core 0 with interrupts disabled during each timed loop,
8192 blocks per test. It measures the engine render only. The normal firmware's
optional telemetry measures the complete card, including core 0 and the ring
buffer.

Repeat with `-DPLATES_CLOCK_KHZ=144000` for the 144 MHz numbers.

On macOS:

```sh
ls /dev/cu.usbmodem*
screen /dev/cu.usbmodem... 115200
```

If no `/dev/cu.usbmodem*` device appears, check the USB cable (data, not
charge-only), use a direct Mac port, and confirm the Computer is acting as a
USB device rather than a host.

## How to measure

### Scope method (optional)

- Probe **GPIO 0**.
- GPIO 0 is high while core 1 is rendering a block.
- Block size is 24 samples at 48 kHz, so the block deadline is **500 µs**.
- Core-1 DSP load = high time / 500 µs.
- Run at 144 MHz and 192 MHz.
- Measure with the Main/X/Y knobs static and while sweeping them.

### LED method (quick check)

| LED | Meaning |
|---|---|
| 0 | 1 Hz heartbeat |
| 3 | Latched ring-buffer underrun |
| 4 | Latched block-render overrun |
| 5 | CPU headroom (bright = idle, dark = loaded) |

Switch Down resets the latched overrun/underrun indicators.

### Optional serial telemetry

Build with `-DPLATES_SERIAL_TELEMETRY=ON`, open the USB serial port, and read
one line per second:

```
blk_us last=... max=... over=... under=... blocks=... core0_us last=... max=...
```

Printing from the audio callback can glitch the audio; use this for bench
measurements only.

## Phase 0.1 — null + sine architecture

| Measurement | 144 MHz | 192 MHz | Notes |
|---|---:|---:|---|
| `C_null` (no DSP engine) | | | Not measured; sine build is the first data point |
| Sine static OUT | 4.81 µs / 0.9 % | 3.59 µs / 0.7 % | Measured 2026-12-06 |
| Sine static OUT+AUX | 4.82 µs / 0.9 % | 3.60 µs / 0.7 % | Measured 2026-12-06 |
| Sine swept OUT+AUX | 6.19 µs / 1.2 % | 4.64 µs / 0.9 % | Measured 2026-12-06 |
| Core-0 callback time, max | | | |
| Underruns over 10 min | | | |
| RAM used | ~49 KB | ~53 KB | Bench build with VA linked |
| Flash image | ~46 KB | ~49 KB | Bench build with VA linked |

The first 192 MHz run appeared not to boot because the early bench printed only
once and the serial port was opened late. The 192 MHz build does boot and run on
the test Computer. The v1.4.0 release uses 192 MHz with no overclock; 144 MHz
and 240 MHz remain optional source builds for development.

## Phase 0.2 — Virtual Analog

### Host smoke test (before hardware)

Run:

```sh
g++ -std=c++17 -O2 -I src tools/host_test/va_test.cpp src/engines/va_engine.cpp -o build-host-va
./build-host-va
```

Result on 2026-12-06:

| Check | Result |
|---|---|
| A4 fundamental | 440.0 Hz |
| OUT peak | 28,945 (Q15) |
| AUX peak | 26,871 (Q15) |
| OUT mean / DC | 104.6 (small) |
| AUX mean / DC | −1.6 |
| Output file | `va_a4.wav` (stereo: OUT left, AUX right) |

This is a “not silent, not clipped, not wildly out of tune” check. It is not
an A/B against Plaits.

### Hardware bench

First run, before the fast `fmac1` change, at 144 MHz:

| Measurement | 144 MHz | Notes |
|---|---:|---|
| `C_va_out` (A4, OUT only) | 136.77 µs / 27.3 % | |
| `C_va_aux` (A4, OUT+AUX) | 243.14 µs / 48.6 % | |
| `C_va_aux` (A4, H/T/M swept) | 260.14 µs / 52.0 % | |
| `C_va_aux` (C2) | 236.61 µs / 47.3 % | |
| `C_va_aux` (C7) | 272.44 µs / 54.4 % | |
| `A` (AUX multiplier) | ≈ 1.80 | AUX roughly doubles the engine cost |

Second run, with the fast 32-bit `fmac1`, at 144 MHz:

| Measurement | 144 MHz | Notes |
|---|---:|---|
| `C_va_out` (A4, OUT only) | 137.37 µs / 27.4 % | No measurable change |
| `C_va_aux` (A4, OUT+AUX) | 244.26 µs / 48.8 % | No measurable change |
| `C_va_aux` (A4, H/T/M swept) | 257.36 µs / 51.4 % | No measurable change |
| `C_va_aux` (C2) | 237.26 µs / 47.4 % | No measurable change |
| `C_va_aux` (C7) | 275.50 µs / 55.1 % | No measurable change |

192 MHz run, same fast `fmac1`, same test Computer:

| Measurement | 192 MHz | Notes |
|---|---:|---|
| `C_va_out` (A4, OUT only) | 103.03 µs / 20.6 % | |
| `C_va_aux` (A4, OUT+AUX) | 183.19 µs / 36.6 % | |
| `C_va_aux` (A4, H/T/M swept) | 193.02 µs / 38.6 % | |
| `C_va_aux` (C2) | 177.94 µs / 35.5 % | |
| `C_va_aux` (C7) | 206.62 µs / 41.3 % | Worst measured case |

240 MHz experimental run, 1.25 V:

| Measurement | 240 MHz | Notes |
|---|---:|---|
| Sine static OUT | 2.87 µs / 0.5 % | |
| Sine static OUT+AUX | 2.88 µs / 0.5 % | |
| Sine swept OUT+AUX | 3.71 µs / 0.7 % | |
| `C_va_out` (A4, OUT only) | 82.42 µs / 16.4 % | |
| `C_va_aux` (A4, OUT+AUX) | 146.55 µs / 29.3 % | |
| `C_va_aux` (A4, H/T/M swept) | 154.41 µs / 30.8 % | |
| `C_va_aux` (C2) | 142.35 µs / 28.4 % | |
| `C_va_aux` (C7) | 165.30 µs / 33.0 % | Worst measured case |

The fast `fmac1` was exactly correct but **did not improve speed**. The
bottleneck is not the 64-bit multiply; it is the oscillator edge/sync logic,
branches and divisions in `vso_render`/`vsaw_render`.

### Fast `fmac1` check

`tools/host_test/fmac_test.cpp` compares the 32-bit high-multiply version
against the reference 64-bit version over 5,000,000 random pairs plus edge
cases. Result: exact match. The VA host WAV is also byte-identical before and
after the change.

### Wavetable host smoke test

Run:

```sh
g++ -std=c++17 -O2 -I src tools/host_test/wt_test.cpp src/engines/wavetable_engine.cpp src/engines/va_engine.cpp -o build-host-wt
./build-host-wt
```

Result on 2026-12-06, A4, H/T/M 64, with the engine's 0.6 post gain applied:

| Check | Result |
|---|---|
| Fundamental | 440.0 Hz |
| OUT peak | 26,759 (Q15) |
| AUX peak | 26,419 (Q15) |
| OUT mean / DC | −1.2 |
| AUX mean / DC | −1.2 |
| Output file | `wt_a4.wav` (stereo: OUT left, AUX right) |

The raw engine output before the 0.6 gain peaks around 44,599; this is expected
and is why Plaits applies the post gain/limiter. The waveform zero-crossing
count is twice the fundamental because of its harmonic content; the FFT
confirms 440 Hz.

Hardware Wavetable bench at 240 MHz:

| Measurement | 240 MHz | Notes |
|---|---:|---|
| Wavetable A4 | 246.30 µs / 49.2 % | Mono-first; AUX is included |
| Wavetable A4 swept | 247.63 µs / 49.5 % | |
| Wavetable C2 | 246.04 µs / 49.2 % | |
| Wavetable C7 | 246.43 µs / 49.2 % | |

Wavetable is surprisingly flat across pitch, which fits its table-read
structure. It is the heaviest engine measured so far, but it fits in mono with
about half of core 1 left. It is not viable with extra headroom for a second
heavy engine running at the same time, but the card only runs one engine at a
time.

### Chords / String / Modal host smoke test

The vendored DMDaudio macro layer is used to benchmark these three without
extracting each engine separately.

```sh
gcc -std=gnu11 -O2 -I src -c src/engines/macro_port.c -o build-host-macro-port.o
g++ -std=c++17 -O2 -I src tools/host_test/macro_test.cpp src/engines/macro_engine.cpp src/engines/va_engine.cpp build-host-macro-port.o -o build-host-macro
./build-host-macro
```

A4, H/T/M 64, two seconds:

| Engine | Peak | Mean | File |
|---|---:|---:|---|
| Chords | 25,774 | −4.4 | `macro_chords.wav` |
| String | 6,026 | −0.8 | `macro_string.wav` |
| Modal | 24,439 | −0.8 | `macro_modal.wav` |

All three are non-silent and stable. The String engine is quieter by design
before its post gain/limiter.

Hardware bench at 240 MHz (the small 3-engine build ran from RAM):

| Engine / case | Time | Load |
|---|---:|---:|
| Chords A4 | 232.50 µs | 46.5 % |
| Chords A4 swept | 206.58 µs | 41.3 % |
| Chords C2 | 228.54 µs | 45.7 % |
| Chords C7 | 206.84 µs | 41.3 % |
| String A4 | 357.45 µs | 71.4 % |
| String A4 swept | 338.56 µs | 67.7 % |
| String C2 | 357.39 µs | 71.4 % |
| String C7 | 339.84 µs | 67.9 % |
| Modal A4 | 811.19 µs | 162.2 % |
| Modal A4 swept | 977.85 µs | 195.5 % |
| Modal C2 | 851.86 µs | 170.3 % |
| Modal C7 | 811.19 µs | 162.2 % |

Results:

- **Chords passes**: 41–47 % mono, similar to Wavetable.
- **String is marginal**: 68–71 % mono. It fits numerically but leaves little
  margin; not a comfortable v1 model.
- **Modal fails**: 162–196 %, well past the 48 kHz deadline. It is out.
- Wavetable and Chords can both live in the card because only one engine runs
  at a time. AUX on cheap models; Wavetable/Chords mono.

### Gate conclusion from the measured VA cost

At **144 MHz**:

- AUX multiplier `A ≈ 1.8`: AUX roughly doubles the engine cost.
- Mono VA: **27.4 %** → within the 25–35 % band.
- VA with AUX: **48.8–55.1 %** → above the 35 % gate.

At **192 MHz**:

- Mono VA: **20.6 %** → comfortable.
- VA with AUX: **36.6–41.3 %** → just above the 35 % gate; workable on core 1.
- A mono six-model cheap-engine card is feasible: VA, Waveshaping, 2-op FM,
  Kick, Noise, Grain.
- Four to six cheap models with AUX are feasible; Swarm is borderline.
- Wavetable, Chords, Modal, String and 6-op remain unlikely at 192 MHz.
- A full 8-model Plaits experience is still not supported.

At **240 MHz** (experimental, 1.25 V):

- Mono VA: **16.4 %**.
- VA with AUX: **29.3–33.0 %** → back under the 35 % gate.
- Cheap models with AUX should fit comfortably.
- Using the fixed-point relative costs, the heavy models land roughly at:
  - Chords/String mono: ~33–35 %;
  - Wavetable/Modal mono: ~40 %;
  - heavy models with AUX: ~65–82 %, so they must run mono.
- Because only one engine runs at a time, a **mono-first 8-model card** with
  one or two heavy models is plausible at 240 MHz. AUX is available on cheap
  models; heavy models run mono.
- Wavetable measured at **49.2–49.5 % mono** and fits.
- Chords measured at **41.3–46.5 % mono** and fits.
- String measured at **67.7–71.4 % mono**: marginal. It fits numerically but
  leaves little margin; treat it as a v2/optimisation candidate.
- Modal measured at **162–196 %**: it does not fit at 48 kHz. Modal is out.
- This is a reduced-scope card: mono for Wavetable/Chords, AUX for the cheap
  engines, and a 240 MHz overclock that must prove stable.

The viable v1 shape is now:

- cheap models with AUX: VA, Waveshaping, 2-op FM, Kick, Noise, Grain/Swarm;
- heavy models mono: Wavetable, Chords;
- String: optional, only if optimised;
- Modal: out.

The next bench should measure the remaining cheap candidates (Waveshaping,
2-op FM, Noise, Kick, Grain, Swarm) so the final eight-model set can be chosen
from real numbers.

**Update: the final XIP build crashed.** The full candidate set (WSH, FM, NOISE,
BD, GRAIN, SWARM, CHORD, WAVETABLE) uses ~225 KB of static RAM with
`copy_to_ram`, plus heap and stack. The XIP build at 240 MHz is not stable on
the test Computer. The earlier 240 MHz numbers were valid because they ran from
RAM with a smaller engine set. This is the practical ceiling: 240 MHz needs RAM
execution, and the full engine set does not fit. The project then reduced its
scope to the six released models, which do fit in RAM.

## Decision gate

Use the rules in `PLAN.md`:

- `C_va_aux` ≤ 15 % → comfortable 8-model v1 with one heavy model and both outputs.
- 15–25 % → 8 models, heavy models OUT-only or v2.
- 25–35 % → 6 cheap models, no Modal/String, mono default for heavy models.
- > 35 % → stop.
- `A` ≤ 1.3 → both outputs default.
- `A` 1.3–1.8 → both outputs for cheap models, mono for heavy.
- `A` > 1.8 → mono default.

## v1.0 final build

- 240 MHz `copy_to_ram`: 180 KB flash, 185 KB RAM before the macro engine heap
  (~15 KB) and stack. It fits.
- 192 MHz fallback builds from the same source.
- Stereo render host test: OUT and AUX match the existing mono render at mix
  0/127 exactly for all six models.
- Ring buffer: 16 blocks = 8 ms, sized to cover the flash settings save.
- Settings: last flash sector of the 2 MB image, magic/CRC, debounced save with
  a short audio fade.
- Model switching: 8-block fade out, reset, fade in.
- 240 MHz hardware validation passed: all six models, AUX, settings
  persistence and model switching work. The 192 MHz fallback is built.
  Prebuilt UF2s are in `uf2/`.

## v1.4.0 release verification

The release makes no DSP or audio-path changes from v1.4. The single 192 MHz
UF2 was rebuilt from the release source on 2026-12-13. Run the checks with
`sh tools/host_test/run_tests.sh`.

| Check | Result |
|---|---|
| Fixed-point `fmac1` vs 64-bit reference | 5,000,000 random pairs + edge cases, exact |
| First-move `KnobGate` | Threshold and both directions pass |
| VA host smoke test | 440.0 Hz; OUT peak 28,945; AUX peak 26,871 |
| Wavetable host smoke test | OUT peak 26,759; AUX peak 26,419 |
| Six-engine host smoke test | WSH, FM, SWARM, CHORD, WAVETABLE, VA all non-silent |
| Mono/stereo OUT/AUX parity | Zero mismatches for all six models |
| 192 MHz release build | 182,108 B flash; 186,284 B RAM |
| Optional 240 MHz build | Hardware-tested during development; not shipped |
| UF2 checksum | `SHA256SUMS` verified |

## Notes

- The spike is built `copy_to_ram` so XIP cache misses do not distort the
  measurements. The release card also runs from RAM.
- The sine engine is not a Plaits engine; it only proves the ring buffer, audio
  path, control path and instrumentation.

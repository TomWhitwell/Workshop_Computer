# Plates

A six-model tribute to Mutable Instruments Plaits and Émilie Gillet’s work,
ported to the Music Thing Modular Workshop Computer.

**Version 1.4.0**, released 2026-12-13. Plates is a direct fixed-point port of
six Plaits engines, not a reimplementation and not a replacement for the full
Plaits module. Together they form a compact, pitched cross-section of Plaits:
six tonal engines that fit the Workshop Computer and share the same
three-macro playing style. It is a tribute and a way into Plaits, not a
substitute for it.

Plates runs on the stock Workshop Computer at 192 MHz with no overclock. It
provides separate OUT/AUX outputs, an internal low-pass gate and envelope, and
persistent settings.

## A tribute to Plaits

Plates exists because Émilie Gillet designed Plaits and stmlib and shared them
openly. The six engines here are direct ports of that work, adapted to
fixed-point arithmetic for the RP2040. Without the original designs, code and
documentation, this card would not exist.

Plates is an unofficial, independent project. It is not affiliated with or
endorsed by Mutable Instruments or Émilie Gillet. “Plaits” is used only to
describe the source of inspiration; the product is called Plates.

## Install

1. Put the Workshop Computer's program card into bootloader mode so that it
   mounts as an `RPI-RP2` drive.
2. Copy `uf2/plates.uf2` to that drive.

The release firmware is built for 192 MHz at the standard 1.15 V core voltage.
Its SHA-256 checksum is in [`uf2/SHA256SUMS`](uf2/SHA256SUMS).

## Models

| LED | Model | Character |
|---|---|---|
| 0 | Waveshaping | Wavefolder |
| 1 | 2-op FM | Classic FM |
| 2 | Swarm | Supersaw/stacked grains |
| 3 | Chords | String-machine/wavetable chords |
| 4 | Wavetable | Four banks of waves |
| 5 | Virtual Analog | Classic sync/detune/waveshape |

The six models cover analog, waveshaping, FM, wavetable, chord and swarm
synthesis. See [`docs/MODELS.md`](docs/MODELS.md) for the per-model H/T/M and
AUX mapping.

## Controls

- **Main** = Harmonics
- **X** = Timbre
- **Y** = Morph
- **Switch Up** = settings: Main = root note at 0 V, X = fine tune, Y = LPG decay
- **Switch Down short** = next model
- **Switch Middle** = play

Settings and the last model are saved to the program card after a short pause.
Knobs use first-move gating when switching between play and settings: after a
mode switch, a knob is ignored until it is moved, then it applies its current
position. The first movement can jump.

## Inputs and outputs

| Jack | Function |
|---|---|
| CV In 1 | V/Oct, 0 V = C4 |
| CV In 2 | Adds to Timbre |
| Audio In 1 | Adds to Harmonics |
| Audio In 2 | Adds to Morph |
| Pulse In 1 | Trigger for the LPG/envelope |
| Pulse In 2 | Next model on each pulse |
| Audio Out 1 | OUT |
| Audio Out 2 | AUX |
| CV Out 1 | LPG envelope |
| CV Out 2 | Pitch CV |
| Pulse Out 1 | Gate |

With no jack in Pulse In 1, the LPG is open and the card drones. With a gate
patched, each rising edge triggers the decay envelope. Audio In 1/2 are
control-rate modulation inputs, suitable for LFOs, envelopes and sequencers,
not audio-rate FM.

## Build

```sh
export PICO_SDK_PATH=/path/to/pico-sdk

cmake -S . -B build -DPLATES_CLOCK_KHZ=192000
cmake --build build -j
```

The firmware is built `copy_to_ram`; the full engine set does not run reliably
from XIP at high clock speeds.

### Advanced builds

CMake also accepts `PLATES_CLOCK_KHZ=144000` and `240000`. These are
development options, not shipped release builds. The 240 MHz build is a
1.25 V overclock and should only be used on hardware known to be stable at
that clock.

## Limitations

- Six models only; no banks, web editor or polyphony.
- Minimal LPG, not the full Plaits vactrol/LPG model.
- String, Modal, Speech, Formant, Additive, Particle, 6-op and Noise are not
  included.
- The excluded models are not lesser; many are percussive, noisy,
  physical-model or speech engines, or need more CPU, memory or a different
  playing interface than this card provides.
- Settings save causes a brief, faded audio gap.

## Development

The implementation plan is retained as a historical design record in
[`PLAN.md`](PLAN.md). Bench measurements and the development history are in
[`docs/MEASUREMENTS.md`](docs/MEASUREMENTS.md) and
[`docs/DEVLOG.md`](docs/DEVLOG.md). Run the host checks with:

```sh
sh tools/host_test/run_tests.sh
```

## Credits and licence

- Plaits and stmlib by Émilie Gillet / Mutable Instruments, MIT. Plates is
  built on those designs and the generous sharing of knowledge around them.
- Fixed-point Plaits engines from `DMDaudio/plaits-on-models` and
  `gdeo607/digi1_mods`, MIT.
- `ComputerCard.h` by Chris Johnson / Music Thing Modular, MIT.

The Plates integration, adaptations and documentation are MIT licensed.
See [`LICENSE`](LICENSE) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
All upstream notices are retained.

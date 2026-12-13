# Plates

A six-model tribute to Mutable Instruments Plaits and Émilie Gillet’s work,
ported to the Music Thing Modular Workshop Computer.

**Version 1.4.0**, released 2026-12-13.

Plates is a compact, pitched cross-section of Plaits: six tonal engines that
fit the Workshop Computer and share the same three-macro playing style. The
engines are direct fixed-point ports of Plaits-derived code, not
reimplementations. Plates is a way into the Plaits approach, not a replacement
for the full module.

It runs on the stock Workshop Computer at 192 MHz with no overclock. Each model
has a main **OUT** and a related **AUX** output, plus an internal low-pass gate
and envelope for shaping notes.

## Quick start

1. Install `uf2/plates.uf2` as described below.
2. Leave the switch in the middle to play. The lit LED shows the current model.
3. Turn **Main**, **X** and **Y** to explore Harmonics, Timbre and Morph.
4. Tap **Down** to move through the six models.
5. Patch a sequencer or keyboard to **CV In 1** for pitch and **Pulse In 1**
   for notes. Take audio from **OUT**; **AUX** is the model's alternate voice.

With nothing patched into **Pulse In 1**, the gate stays open and the card
drones. A pulse or gate retriggers the built-in decay envelope.

## Install

1. Put the Workshop Computer's program card into bootloader mode so that it
   mounts as an `RPI-RP2` drive.
2. Copy `uf2/plates.uf2` to that drive.

This is the only release firmware. It is built for 192 MHz at the standard
1.15 V core voltage. The SHA-256 checksum is in
[`uf2/SHA256SUMS`](uf2/SHA256SUMS).

## Controls

| Control | Play mode | Settings mode (switch Up) |
|---|---|---|
| **Main** | Harmonics | Root note at 0 V |
| **X** | Timbre | Fine tune |
| **Y** | Morph | LPG decay |
| **Switch Middle** | Play | |
| **Switch Down** | Next model | |
| **Switch Up** | Settings | |

Settings and the last model are saved automatically after a short pause. When
you move between play and settings, a knob is ignored until you turn it. Its
first movement may jump to the knob's current position.

## Models

| LED | Model | Sound |
|---|---|---|
| 0 | Waveshaping | Wavefolder and asymmetric shaping |
| 1 | 2-op FM | Classic FM tones, from smooth to metallic |
| 2 | Swarm | Stacked grains and supersaw-like ensembles |
| 3 | Chords | Four-note chords with an organ-to-wavetable blend |
| 4 | Wavetable | Four banks of scanable waves |
| 5 | Virtual Analog | Detuned saw and square, sync and shaping |

The six models cover analog, waveshaping, FM, wavetable, chord and swarm
synthesis. See [`docs/MODELS.md`](docs/MODELS.md) for the full Harmonics,
Timbre, Morph and AUX mapping.

## Patch ideas

- **Play it as a voice:** pitch CV to **CV In 1**, gate to **Pulse In 1**, and
  **OUT** to your mixer or filter. Use **AUX** as a second colour.
- **Change models on the clock:** send a clock or gate to **Pulse In 2** and
  each pulse advances one model.
- **Animate the macros:** patch an LFO, envelope or sequencer to **Audio In 1**
  (Harmonics), **Audio In 2** (Morph) or **CV In 2** (Timbre).
- **Shape the note:** **CV Out 1** follows the built-in envelope and
  **Pulse Out 1** is its gate. Use them to open a filter or fire another voice.
- **Play the pitch:** **CV Out 2** carries the played pitch as a MIDI-note CV.

## Jacks

| Jack | Function |
|---|---|
| CV In 1 | Pitch, 1 V/oct, 0 V = C4 |
| CV In 2 | Adds to Timbre |
| Audio In 1 | Control-rate CV added to Harmonics |
| Audio In 2 | Control-rate CV added to Morph |
| Pulse In 1 | Trigger for the LPG and envelope |
| Pulse In 2 | Next model on each pulse |
| Audio Out 1 | Main OUT |
| Audio Out 2 | Model-dependent AUX |
| CV Out 1 | LPG envelope |
| CV Out 2 | Played pitch as a MIDI-note CV |
| Pulse Out 1 | Gate |

Audio In 1/2 are DC-coupled control inputs, updated every 1.33 ms. They are
made for LFOs, envelopes and sequencers, not audio-rate FM.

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

- Six models in one bank; no additional banks, web editor or polyphony.
- The low-pass gate is simplified. It shapes notes and drones, but it is not
  the full Plaits vactrol/LPG model.
- String, Modal, Speech, Formant, Additive, Particle, 6-op and Noise are not
  included.
- The excluded models are not lesser; many are percussive, noisy,
  physical-model or speech engines, or need more CPU, memory or a different
  playing interface than this card provides.
- Saving settings causes a brief, faded audio gap.

## Development

The implementation plan is retained as a historical design record in
[`PLAN.md`](PLAN.md). Bench measurements and development history are in
[`docs/MEASUREMENTS.md`](docs/MEASUREMENTS.md) and
[`docs/DEVLOG.md`](docs/DEVLOG.md). Run the host checks with:

```sh
sh tools/host_test/run_tests.sh
```

## A tribute to Plaits

Plates exists because Émilie Gillet designed Plaits and stmlib and shared them
openly. The six engines here are direct ports of that work, adapted to
fixed-point arithmetic for the RP2040. The selection covers the pitched,
three-macro core of Plaits; the engines that remain out of reach are just as
interesting, but many need more processing, memory or a different interface.

Plates is an unofficial, independent project. It is not affiliated with or
endorsed by Mutable Instruments or Émilie Gillet. “Plaits” is used only to
describe the source of inspiration; the product is called Plates.

## Credits and licence

- Plaits and stmlib by Émilie Gillet / Mutable Instruments, MIT. Plates is
  built on those designs and the generous sharing of knowledge around them.
- Fixed-point Plaits engines from `DMDaudio/plaits-on-models` and
  `gdeo607/digi1_mods`, MIT.
- `ComputerCard.h` by Chris Johnson / Music Thing Modular, MIT.

The Plates integration, adaptations and documentation are MIT licensed.
See [`LICENSE`](LICENSE) and [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
All upstream notices are retained.

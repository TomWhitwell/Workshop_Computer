# Plates models

Six models, one bank. LED 0 is Waveshaping; LED 5 is Virtual Analog.

| LED | Model | Harmonics | Timbre | Morph | AUX |
|---|---|---|---|---|---|
| 0 | Waveshaping | Waveshaper curve | Wavefolder amount | Waveform asymmetry | Variant using a second fold curve |
| 1 | 2-op FM | Frequency ratio | Modulation index | Feedback amount and type | Sub-oscillator |
| 2 | Swarm | Pitch spread | Grain density | Grain duration / overlap | Sine-wave variant |
| 3 | Chords | Chord type | Inversion and transposition | String-machine registration into wavetables | Root note of the chord |
| 4 | Wavetable | Bank selection | Row / brightness | Column / wave position | Low-fi 5-bit version |
| 5 | Virtual Analog | Detune between the two oscillators | Variable square, then hard sync | Variable saw / notch shape | Sum of two hard-synced waves |

`CV In 2` adds to **Timbre** for every model. `Audio In 1` adds to
**Harmonics**, and `Audio In 2` adds to **Morph**. The audio inputs are
DC-coupled CV inputs here, updated at the control rate (1.33 ms); they are
ideal for LFOs, envelopes and sequencers, not true audio-rate FM.

## Common controls

- **Main** = Harmonics
- **X** = Timbre
- **Y** = Morph
- **CV In 1** = V/Oct, 0 V = C4
- **Pulse In 1** = trigger
- **Pulse In 2** = next model on each pulse
- **Audio Out 1 / 2** = OUT / AUX
- **CV Out 1** = LPG envelope
- **CV Out 2** = pitch
- **Pulse Out 1** = gate

## Trigger and LPG

- With no jack in **Pulse In 1**, the LPG is open and the card drones.
- With a gate in **Pulse In 1**, each rising edge triggers the decay envelope and strikes the LPG.
- **Switch Up** = settings:
  - Main = root note at 0 V (default C4)
  - X = fine tune in cents
  - Y = LPG decay
- Settings and the last model are saved to the program card after a short pause.

## Model notes

### Waveshaping

An asymmetric triangle through a waveshaper and wavefolder. Harmonics selects the waveshaper curve; Timbre is the fold amount; Morph is the asymmetry. AUX uses the second fold curve.

### 2-op FM

A sine modulator and carrier. Harmonics sets the ratio; Timbre is the modulation index; Morph is feedback. Around the centre Morph is gentle; past it the feedback becomes rough. AUX is a sub-oscillator.

### Swarm

Eight enveloped saws (OUT) and sines (AUX). Harmonics randomises pitch; Timbre sets grain density; Morph sets grain duration and overlap. Fully clockwise, the grains merge into a stack of frequency-modulated waves; that is the supersaw setting.

### Chords

Four-note chords with a string-machine organ crossfading into a wavetable voice. Harmonics selects the chord; Timbre selects the inversion/transposition; Morph moves from the organ registration into the wavetable. AUX is the root note.

### Wavetable

Four banks of 8x8 waves. Harmonics selects the bank; Timbre selects the row; Morph selects the column. AUX is a deliberately low-fi 5-bit version.

### Virtual Analog

Two detuned oscillators. Harmonics sets the detune; Timbre moves the square from narrow pulse through full square into hard-sync formants; Morph moves the saw from triangle to saw with a notch. AUX is the hard-synced pair.

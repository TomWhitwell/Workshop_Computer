# Plates models

Plates has six pitched models in one bank. The lit LED shows the current model;
tap **Down** to advance. Every model uses the same three macro controls:

- **Main = Harmonics**
- **X = Timbre**
- **Y = Morph**

**OUT** is the main voice. **AUX** is a related secondary voice that changes
with the model.

| LED | Model | Harmonics | Timbre | Morph | AUX |
|---|---|---|---|---|---|
| 0 | Waveshaping | Waveshaper curve | Wavefolder amount | Waveform asymmetry | Variant using a second fold curve |
| 1 | 2-op FM | Frequency ratio | Modulation index | Feedback amount and type | Sub-oscillator |
| 2 | Swarm | Pitch spread | Grain density | Grain duration and overlap | Sine-wave variant |
| 3 | Chords | Chord type | Inversion and transposition | Organ-to-wavetable blend | Root note of the chord |
| 4 | Wavetable | Bank selection | Row and brightness | Column and wave position | Low-fi 5-bit version |
| 5 | Virtual Analog | Detune between the oscillators | Square shape into hard sync | Saw shape and notch | Sum of the two hard-synced waves |

`CV In 2` adds to **Timbre** on every model. `Audio In 1` adds to
**Harmonics**, and `Audio In 2` adds to **Morph**. These are DC-coupled,
control-rate inputs, updated every 1.33 ms. They suit LFOs, envelopes and
sequencers; they are not audio-rate FM inputs.

## Common controls

- **Main** = Harmonics
- **X** = Timbre
- **Y** = Morph
- **CV In 1** = pitch, 1 V/oct, 0 V = C4
- **Pulse In 1** = trigger
- **Pulse In 2** = next model on each pulse
- **Audio Out 1 / 2** = OUT / AUX
- **CV Out 1** = LPG envelope
- **CV Out 2** = played pitch
- **Pulse Out 1** = gate

## Trigger and LPG

- With no jack in **Pulse In 1**, the LPG stays open and the card drones.
- With a gate or pulse in **Pulse In 1**, each rising edge retriggers the
  internal decay envelope and strikes the LPG.
- **Switch Up** opens the settings:
  - Main = root note at 0 V (default C4)
  - X = fine tune in cents
  - Y = LPG decay
- Settings and the last model are saved to the program card after a short
  pause.

## Model notes

### Waveshaping

An asymmetric triangle passes through a waveshaper and wavefolder. Harmonics
selects the shaping curve, Timbre sets the fold amount, and Morph adds
asymmetry. AUX uses a second fold curve. Start with Morph low and sweep Timbre
to hear the fold open.

### 2-op FM

A sine modulator and carrier. Harmonics sets the frequency ratio, Timbre sets
the modulation index, and Morph controls feedback. Around the centre Morph is
gentle; past it the feedback becomes rough. AUX is a sub-oscillator.

### Swarm

Eight enveloped saws feed OUT; AUX carries a sine version. Harmonics spreads
the pitch, Timbre sets grain density, and Morph sets grain duration and overlap.
With Morph fully clockwise, the grains merge into a frequency-modulated
supersaw-like stack. Lower Morph for separate, pulsing grains.

### Chords

Four-note chords with a string-machine organ blending into a wavetable voice.
Harmonics selects the chord, Timbre changes the inversion and transposition,
and Morph moves from organ registration to wavetable. AUX is the chord root.

### Wavetable

Four banks of 8x8 waves. Harmonics selects the bank, Timbre selects the row and
brightness, and Morph selects the column and wave position. AUX is a deliberate
low-fi 5-bit version. Slow modulation on Audio In 2 is a good way to scan the
waves.

### Virtual Analog

Two detuned oscillators. Harmonics sets the detune, Timbre moves the square
from narrow pulse through full square into hard-sync formants, and Morph shapes
the saw with a notch. AUX is the hard-synced pair. Small Harmonics changes give
classic detuned saw and square tones; larger Timbre settings move into sync
territory.

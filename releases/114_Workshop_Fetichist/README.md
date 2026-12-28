# Workshop Fetichist

**Workshop Fetichist** turns the Music Thing Modular Workshop System into a harsh, semi-random drum machine and noise processor inspired by the Body Synths Metal Fetishist. It combines a looping random CV sequencer, probability-based trigger skipping, a white noise generator, external audio processing and two aggressive effects.

The sequencer can also be used on its own as a source of random control voltage and rhythmic gates.

- Firmware: **v1.1.0**
- Creator: **ikkini**
- Source code: [github.com/ikkini1/workshop-fetichist](https://github.com/ikkini1/workshop-fetichist)

The firmware is designed for Workshop Computer hardware revision 1.1.

## Quick start

1. Set the Z switch to **Middle (Play)**.
2. Leave Pulse In 1 unpatched to use the internal clock.
3. Turn Main fully counter-clockwise for a new random CV value on every step.
4. Turn Y to introduce skipped steps. Played steps appear at Pulse Out 1; skipped steps appear at Pulse Out 2.
5. Patch VCO1 Sine output to the Audio Input 1 of the Computer.
6. Patch CV2 out to the FM input of VCO1.
7. Patch Audio Out 1 to your mixer.
8. Move Z to **Down** to adjust the effects and internal tempo while the sequencer keeps running.

![Workshop Fetichist Basic patch](Images/WorkshopFetichist.png)

## Controls

### Z switch

- **Up — Stop / CV 1 setup:** stops the sequencer, clears the trigger outputs and envelope. Main selects the CV 1 quantizer, X selects its base voltage range (0–1 V to 0–5 V), and Y selects chromatic transposition (0–11 semitones).
- **Middle — Play:** runs the sequencer. Main controls random/loop behaviour, X controls the crossfader CV amount and Y controls skip probability.
- **Down — Effects / Tempo / External clock ratio:** the sequencer continues running. Main controls effect dry/wet, X blends Bitcrusher and Distortion, and Y controls the internal tempo or the external clock ratio, depending on the selected clock source.

### Main

In Play mode:

- Fully counter-clockwise: generate a fresh random value at every step.
- Above the minimum position: create a random loop between 2 and 32 steps. Changing the requested loop length creates a new random loop.

In Down mode, Main adjusts the effects dry/wet amount.

In Stop mode (Z Up), Main selects the CV 1 quantizer:

- Minimum: no quantization.
- Chromatic
- Major
- Minor
- Major Pentatonic
- Minor Pentatonic
- Dorian

### X

In Play mode, X attenuates the sequencer CV used internally to control the crossfader. This lets the sequence move the mix between the external audio input and white noise.

In Down mode, X blends the two effects: Bitcrusher at one end, Distortion at the other.

In Stop mode (Z Up), X selects the base voltage range for CV Out 1: 0–1 V, 0–2 V, 0–3 V, 0–4 V or 0–5 V. This range applies to the generated CV before chromatic transposition.

### Y

In Play mode, Y sets the probability of skipping a step, from 0 to 95%.

In Down mode, Y sets the internal tempo from 20 to 300 BPM when using the internal clock. When Pulse In 1 is the clock source, Y instead selects the external clock ratio.

In Stop mode (Z Up), Y selects chromatic transposition for CV Out 1, from 0 to 11 semitones:

- 0: C
- 1: C#
- 2: D
- 3: D#
- 4: E
- 5: F
- 6: F#
- 7: G
- 8: G#
- 9: A
- 10: A#
- 11: B

Transposition is applied after random/sequence generation and quantization. It can extend beyond the selected base voltage range.

## Clocking

The clock source priority is:

1. USB MIDI Clock
2. Pulse In 1
3. Internal clock

USB MIDI Clock follows standard MIDI timing (24 clock ticks per quarter note). Its timing and behaviour are unchanged in V1.1.

With no MIDI clock and no cable in Pulse In 1, the internal clock runs at the tempo set by Y in Down mode (20–300 BPM).

- **Pulse In 1:** external clock input, designed for a 24 PPQN clock signal. In Down mode, Y selects one of eight clock ratios:
  - Direct: one sequencer step for every incoming pulse.
  - ÷8
  - ÷4
  - ÷2
  - ×1
  - ×2
  - ×4
  - ×8

  The selected ratio is applied to the incoming 24 PPQN clock. Ratio changes are synchronized to the next beat boundary. Direct mode is the default setting.

- **Pulse In 2:** gate input for double speed. A high gate doubles the sequencer step rate.

The external clock ratios only affect Pulse In 1. USB MIDI Clock retains its standard timing and is not affected by these settings.

## Inputs

| Input | Function |
| --- | --- |
| Audio In 1 | External audio input, summed with Audio In 2. |
| Audio In 2 | Second external audio input, summed with Audio In 1. The white-noise generator remains active independently. |
| CV In 1 | Controls the main audio VCA. If unpatched, the VCA is fully open. |
| CV In 2 | Overrides the internal crossfader CV. |
| Pulse In 1 | External 24 PPQN clock input. |
| Pulse In 2 | Gate input for double-speed operation. |

## Outputs

| Output | Function |
| --- | --- |
| Audio Out 1 | Main output: external audio / white-noise crossfade, followed by effects and the VCA. |
| Audio Out 2 | Independent white-noise output, taken before the crossfader and VCA. |
| CV Out 1 | Sequencer CV, updated on every step, including skipped steps. In Stop mode, it can be configured with a 1 V/octave quantizer, selectable scales, base voltage ranges and chromatic transposition. |
| CV Out 2 | Exponential AD envelope, triggered by played steps; range 0–5 V. |
| Pulse Out 1 | 5 ms trigger for a played step. |
| Pulse Out 2 | 5 ms trigger for a skipped step. |

## Sequencer behaviour

Each step generates a random value. At the minimum Main setting, a new value is generated at every step. Turning Main up selects a fixed random loop from 2 to 32 steps; selecting a different loop length generates a new loop.

Y controls the probability of skipping a step, up to 95%. A played step sends a trigger to Pulse Out 1 and triggers the AD envelope on CV Out 2. A skipped step sends a trigger to Pulse Out 2 and does not trigger the envelope.

CV Out 1 is updated on every step, whether the step is played or skipped. In Stop mode (Z Up), its quantization, base voltage range and chromatic transposition can be configured independently.

## Audio path

Audio In 1 and Audio In 2 are summed, with each input reduced by 30% before summing. A white-noise source runs independently and is also available directly at Audio Out 2.

The crossfader blends the external audio mix with white noise:

- With CV In 2 unpatched, the sequencer CV attenuated by X controls the crossfade.
- With CV In 2 patched, the external CV takes control of the crossfade.

The crossfaded signal passes through the effects section and then the VCA. CV In 1 controls the VCA; when it is not patched, the VCA remains fully open.

## Effects

The effects are adjusted in Z Down mode:

- **Bitcrusher:** bitcrushing, downsampling, sample jitter and hard clipping.
- **Distortion:** aggressive saturation.
- **Main:** dry/wet amount.
- **X:** blend between Bitcrusher and Distortion.
- **Y:** internal tempo, or external clock ratio when Pulse In 1 is selected.

The effects are placed after the crossfader and before the VCA.

## Source code and licence

The complete source code and build instructions are available at [github.com/ikkini1/workshop-fetichist](https://github.com/ikkini1/workshop-fetichist).

Workshop Fetichist is distributed under the MIT License. See the [LICENSE](https://github.com/ikkini1/workshop-fetichist/blob/main/LICENSE) file in the source repository.

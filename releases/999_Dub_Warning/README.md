# Dub Warning

Status: Beta.

Dub Warning is a playable siren oscillator for the Music Thing Modular Workshop
Computer. It makes a bright triangle-to-square tone, bends it with an internal
LFO, adds a short noisy attack on triggers, and feeds it into a PT2399-style
delay that can smear into a reverb-like dub wash at high repeat settings.
Press Z Down for a short Wheel Up one-shot before a drop,
while Pulse In 1 fires the normal gated siren.
Pulse In 2 is a reset pluck: at fast or audio-rate triggers it becomes a useful
rhythmic/noisy exciter, especially while sweeping Main pitch.

Patch either audio output, grab the knobs, and
hit the switch or a pulse input when you want the siren to shout.

## Choose a version

Both versions include their full source code and build files. Flash one UF2
at a time; either version can be replaced by flashing the other.

| Version | Firmware | Source | Behavior |
| --- | --- | --- | --- |
| Original PT2399-style delay (default) | [DubWarning.uf2](UF2/DubWarning.uf2) | [main.cpp](main.cpp) | Dark, smeared repeats with feedback below unity. In Z Middle, Pulse In 1 starts a fixed fading burst, regardless of gate length. |
| Optional self-oscillating dub delay | [DubWarningSelfOscillation.uf2](UF2/DubWarningSelfOscillation.uf2) | [self_oscillation/main.cpp](self_oscillation/main.cpp) | Y's top range allows self-oscillation, with smooth time sweeps, soft saturation and clearer, bass-filtered repeats. In Z Middle, Pulse In 1 holds the siren open while the gate is high, then releases over about half a second. |

The optional version has passed user-reported hardware testing on a single
device. Its [version notes](self_oscillation/README.md) explain the delay,
gate behavior, build instructions and software checks. X remains the siren
sweep control in both versions; Y controls the delay.

## Controls

The tables below describe the original version. The optional version shares
these connections and controls, with the Y and Pulse In 1 differences above.

| Control | Function |
| --- | --- |
| Main | Base pitch, unless Audio In 2 is patched |
| X | Siren sweep rate and pitch bend depth |
| Y | PT2399-style delay character: time, modulation, repeats, dirt, and wet level |
| Z Up | Continuous siren |
| Z Middle | Gated mode. Pulse In 1 fires the siren, then it fades away |
| Z Down | Fire Wheel Up one-shot and reset phase |

## Inputs

| Input | Function |
| --- | --- |
| Audio In 1 | Extra pitch modulation |
| Audio In 2 | Main pitch CV override. When patched, it defeats the Main knob |
| CV In 1 | Extra pitch modulation |
| CV In 2 | Siren color and drive modulation |
| Pulse In 1 | Fire gated siren |
| Pulse In 2 | Reset oscillator/LFO phase and create a short pluck |

## Outputs

| Output | Function |
| --- | --- |
| Audio Out 1 | Main siren through the wet/dry effect mix |
| Audio Out 2 | Alternate direct-plus-echo output |
| CV Out 1 | Internal LFO |
| CV Out 2 | Gate / hit envelope |
| Pulse Out 1 | Gate while the siren or Wheel Up gesture is active |
| Pulse Out 2 | Short hit pulse on trigger/reset/Wheel Up |

## LEDs

| LED | Meaning |
| --- | --- |
| LED0 | Siren level / active gate |
| LED1 | Active Main pitch source: Main knob or Audio In 2 override |
| LED2 | X sweep knob position |
| LED3 | Y delay/effect knob position |
| LED4 | Internal siren LFO |
| LED5 | Wheel Up / hit envelope while active, otherwise echo return level |

## Test

Choose either firmware above. The shared hardware checklist and
version-specific checks are in [TEST_PROCESS.md](TEST_PROCESS.md).

## Development notes

The firmware uses the `ComputerCard` framework and keeps the audio callback
integer-only. `CV In 2` handles oscillator color so the Y knob can stay focused
on the effect. `DubWarning.uf2` includes the PT2399-style delay:
darker repeats, slight clock dirt, smeared feedback, and reverb-like wash at
longer settings. Press the switch Down to fire Wheel Up. It temporarily
overrides the free siren sweep with a short trilled pitch phrase and stronger
delay send. Audio In 2 uses jack detection, so the Main knob is only defeated
when a cable is patched.

Build in the repository dev container from this directory:

```sh
make
```

The dev container will configure CMake, build the firmware, and stage the UF2 in
`UF2/`.

## Release notes

### Beta testing

Passed hardware testing on a single device.

### Optional self-oscillating version

Added a second firmware choice with its own source in `self_oscillation/`.
It adds gate-following Pulse In 1, feedback up to 112.5%, smooth delay-time
sweeps, soft saturation, DC/bass removal, and a brighter echo return. The
original firmware and source remain available unchanged.

## Credits

- Dub Warning for the Workshop Computer by Adrian Vos, 2026.
- ComputerCard is the Music Thing Modular card library by Chris Johnson, MIT,
  included here as `ComputerCard.h`.
- Music Thing Modular Workshop System Computer by Tom Whitwell / Music Thing
  Modular.

## License

Dub Warning is released under the [MIT License](LICENSE). `ComputerCard.h`
keeps its own MIT license and attribution to Chris Johnson.

## Firmware distribution notices

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for dependency
copyright and license texts. Keep the accompanying `NOTICE.txt` with
each UF2 when redistributing it.

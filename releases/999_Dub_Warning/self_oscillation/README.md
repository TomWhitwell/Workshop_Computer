# Dub Warning — optional self-oscillation version

An optional version of card 999 with self-oscillating dub delay and gate-following
Pulse In 1. It has passed user-reported hardware testing on a single device.

Flash [DubWarningSelfOscillation.uf2](../UF2/DubWarningSelfOscillation.uf2).
Review this version's [source code](main.cpp), or compare it with the
[original source](../main.cpp). The original version remains available as
[DubWarning.uf2](../UF2/DubWarning.uf2). See the [main README](../README.md)
for shared controls and connections.

## Pulse In 1 gate behavior

In Z Middle, Pulse In 1 holds the siren envelope at full level while the
incoming gate is high. When the gate falls, the existing release begins
(about 0.51 seconds at 48 kHz). A rising edge still resets oscillator phase
and fires the noisy attack once; holding the gate does not retrigger it.
Pulse In 2's reset/pluck and the Z Up/Down behaviors are unchanged.

## Feedback change

Y retains its original response through raw value 3072 (about 75% travel).
Above that point, the feedback coefficient rises smoothly to 4608/4096
(112.5%) at full clockwise, in both normal and Wheel Up modes. Normal
feedback reaches unity at raw Y = 3568 (87.1% travel); Wheel Up reaches
unity at Y = 3661 (89.4%). Filtering means the audible onset depends on
the signal frequency.

## Dub delay character

Delay time now uses a smoothed fractional read position with linear
interpolation. Turning Y bends the echo pitch instead of jumping between
whole-sample taps. Smoothing has an approximately 85 ms time constant, with
a maximum movement of 0.25 sample per sample for larger sweeps.

The delay input and output mixes use symmetric soft saturation: small signals
pass unchanged, and larger signals progressively compress towards the output
limits. The original siren waveform/drive stays unchanged. The old bit-depth
reduction has been removed from the delay write path.

A DC blocker in the feedback path removes steady offsets and very low
frequencies (approximately 120 Hz corner). Both audio outputs take their echo
from this return. This prevents steady offsets circulating indefinitely while
allowing audible AC feedback to build. The main low-pass is now around
5.5 kHz throughout Y's range, with only 25% of the slower smear filter mixed
in. This keeps more definition on each repeat and reduces bass buildup
compared with the earlier two dark filters in series. The high-pass affects
the echo return, leaving the dry siren's bass intact.

Gentle wow now runs at approximately 0.2–0.35 Hz with a depth of 2–5 samples,
rather than the original multi-minute modulation cycle. Y still combines
delay time, feedback, dirt and wet mix; X still controls the siren sweep
speed/depth and Wheel Up trill, rather than delay time.

## Try it

1. Select Z Middle and connect the KeyStep gate to Pulse In 1. Hold a key:
   the siren should remain open until you release it, then fade out.
2. Turn Y fully clockwise, play a note, then release it. The delay should
   continue and build into a saturated oscillating wash.
3. Turn Y below the top quarter to return to decaying repeats.
4. Try Z Down to check the same feedback range during Wheel Up.
5. While echoes are sounding, sweep Y slowly to hear the pitch glide.

## Validation

The RP2040 Release build passes. Host checks compile the actual callback
against an I/O stub and verify gate hold/release/retrigger, Pulse In 2,
Z Up/Down, symmetric bounded saturation, DC rejection, feedback-filter
bass rejection and presence retention, fractional delay reads
including buffer wrap, and bounded time sweeps in both directions.

At maximum Y, a one-second gate sustained AC feedback through 12 seconds:
the final second measured about 736 output units AC RMS, with mean about
0.1 units. Turning Y to zero then reduced the output to zero within five
seconds. The author also confirmed the gate behavior and revised delay work
as desired on hardware. Host checks do not measure the real-time CPU budget.

Run the host checks from this directory with:

```sh
python3 tests/verify_dsp.py
```

## Build

With the Pico SDK and ARM toolchain installed, run from this directory:

```sh
cmake -S . -B build -DPICO_SDK_PATH="$PICO_SDK_PATH" -DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
cp build/DubWarningSelfOscillation.uf2 ../UF2/
```

Keep `../UF2/NOTICE.txt` with the firmware when redistributing it. See
`THIRD_PARTY_NOTICES.md` and `licenses/TOOLCHAIN_NOTICES.txt` for the
accompanying dependency notices.

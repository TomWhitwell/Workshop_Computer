# Tyche

**Tyche is a probability-based sequencer** (a "seqwhenser", if you will). Give every step its own chance of
triggering: choose which loops it plays in, and the probability it will play in those loops. Simple variations keep
loops recognisable but interesting — with more tweaking, things have the potential to get surprisingly complex
surprisingly quickly.

With Tyche, you write a short tune (or start from the one it comes with), then manipulate it with chance: thin it out
or fill it in, offset the probabilities along the sequence, transpose the melody, flip its direction, throw in
ratchets, or let things evolve with input voltages. Every control does something you can hear straight away, which is
nice for jamming and performance.

Tyche plays in one of eight scales (you choose), so it's simple to program a pattern that sounds good (by default
it's in C major pentatonic). You set each step's length and chance, on every loop or only some loops. If you want,
you can patch in voltages to change the probabilities, so the pattern slowly evolves on its own. It can follow an
external clock, and it remembers your sequence when you switch it off.

## Two versions

| Firmware | For |
|---|---|
| `tyche_8step.uf2` | **Start here.** 8 steps: easy to keep track of |
| `tyche_16step.uf2` | 16 steps, for longer melodies once you know your way around (see "The 16-step version" below) |

Both work the same way; one is just longer than the other. If you switch from one to the other, your saved sequence
comes with you.

## Making a sequence (stopped)

Main always picks the step: 1 (fully anticlockwise) to 8 (fully clockwise). Each step plays as you pass it, except
rests.

With Z in the middle:

| Knob | Does |
|---|---|
| X | The step's pitch, from the scale. 12 o'clock is the root, with two octaves either side |
| Y | The step's length, from a short blip (fully anticlockwise) to as long as it can ring (fully clockwise) |

Flip Z up for the step's chance:

| Knob | Does |
|---|---|
| X | Which loops it can play in: every loop, loop 1 of 2, loop 2 of 2, or loop 1 of 4 |
| Y | Its chance in those loops, from never (a rest) to always |

So a step set to loop 2 of 2 at 25% has a one-in-four chance of playing, every other time round.

Hold Z down for the key:

| Knob | Does |
|---|---|
| X | Root note, C to B |
| Y | Scale: major pentatonic, major, Mixolydian, Dorian, minor pentatonic, blues, natural minor, Phrygian |

Each change plays a quick run up one octave. Keep holding and turn Main to hear your sequence in the new key.

A step's pitch waits until you turn X past its note (the note shows on the lights, and where X points blinks), so
moving through the sequence never changes a note by accident. Its length, loops and chance change as soon as you move
their knob. Every change plays the note.

## Playing

Tap Z down to start, and again to stop. It acts when you let go, and always starts from step 1. (Holding Z down
and turning a knob never starts or stops it.)

With Z in the middle:

| Knob | Does |
|---|---|
| Main | Transpose, in steps of the scale: i, ii, iii... and the root an octave up |
| X | Direction: backwards, ping-pong, random, forwards |
| Y | Tempo, 20 to 240 BPM (120 at 12 o'clock). With a clock in Pulse In 1: divide or multiply it, /4 to x4 |

Transpose, direction and loop length wait for the end of the loop. You can also hold Z down to change the root (X) or
scale (Y) while playing: the new key starts with the next loop.

Flip Z up:

| Knob | Does |
|---|---|
| Main | Loop length, 1 to 8 steps |
| X | Chance offset: slides every step's chance and loops along by up to four steps either way, while the notes stay put. 12 o'clock plays them as written |
| Y | All chances: rarer to the left, likelier to the right. Fully clockwise, every step plays on every loop, whatever its loop setting |

These two act at once and leave your sequence as it is. (To make every note longer or shorter, turn the Slope's knob.)

When a knob's job changes, it waits until you turn it past its setting before it takes over, so nothing jumps.
While it waits, its setting shows as a bar and the light where the knob points blinks. After playing, Main keeps your
picked step in the same way: the step it points at blinks until you turn it past.

**Following a drum machine:** with a clock in Pulse In 1, you don't need to tap. The first pulse starts Tyche
from step 1, and when the pulses stop (for about a second, or three of their gaps if slower) it stops too. So press
play and stop on the drum machine and Tyche follows. Tap Z to stop it by hand; it then stays stopped until the
clock stops and starts again. Set the drum machine's clock out to 16th notes (or quarter notes with Y at x4), not a
24-per-beat MIDI-style clock.

## Jacks

| Jack | Does |
|---|---|
| Pulse In 1 | Clock: one pulse is one step (then Y divides or multiplies it). The first pulse starts it from step 1; when the clock stops, so does Tyche |
| Pulse In 2 | Ratchet: the next step (if it plays) becomes 2, 3 or 4 quick hits of the same note, a random number each time. A cable with nothing on the other end gives random ratchets, about every other loop |
| CV In 1 | Evolves chance: once a loop, one random step becomes likelier (positive) or rarer (negative), up to 25% at 5 V |
| CV In 2 | Evolves loops: once a loop, one random step moves a notch rarer (positive) or more often (negative): every loop, 1 of 2 or 2 of 2, 1 of 4 |
| Audio In 1 | Reset: the next step is step 1 |
| Audio In 2 | Transpose: 1 V is an octave, kept in the scale |
| Pulse Out 1 | Voice 1: a pulse for every note that plays |
| Pulse Out 2 | Voice 2: a pulse for every step that doesn't play |
| CV Out 1 | Voice 1 pitch, 1 V per octave. Always positive (0 to about +6 V) |
| CV Out 2 | Voice 2 pitch: the skipped step's own note |
| Audio Out 1 | Voice 1 note length, for a Slope's CV input |
| Audio Out 2 | Voice 2 note length: the skipped step's own length |

CV In 1, CV In 2 and Pulse In 2 all follow the same rule, depending on what's plugged in:

| | CV In 1 / CV In 2 | Pulse In 2 |
|---|---|---|
| No cable | No change | No ratchets |
| A cable with nothing on the other end | Tyche's own random voltage, different for each input, so the rhythm slowly wanders | Random ratchets, about every other loop |
| A cable with a signal | Your voltage decides. Once it has shown a steady voltage, 0 V means no change until you unplug it | Once two of your pulses arrive within 4 seconds, only your pulses ratchet, until you unplug it |

A cable with nothing on the other end can pick up tiny electrical spikes, so Tyche ignores them: a pulse (on
Pulse In 1 or 2, or a reset on Audio In 1) only counts once it has lasted half a millisecond, which any real trigger
does.

CV In 1 and 2 change your sequence for good: you'll find the changes when you stop, and they're saved. While playing,
a changed step flashes twice. A Slope (always positive) slowly fills the sequence in on CV In 1, or thins it out on
CV In 2.

## Starting fresh

The first time you use Tyche it has a short tune ready in C major pentatonic: every step plays on every loop, at 75%
length, at 120 BPM, forwards. This is a nice place to start: I recommend listening to it through a couple of times,
then stopping and playing with the probability of a couple of steps. You can get to quite complex, varying sequences
very quickly.

**Factory reset:** hold Z down while you switch on, and keep holding. After about a second the lights sweep along;
let go and you have that clean slate again, with a brand-new tune. This erases the saved sequence, so only do it when
you mean to. (A quick press at switch-on does nothing.)

## Lights

The top two lights show which half of the sequence you're in: top left for steps 1 to 4, top right for 5 to 8. The
four below are the steps.

While playing, the step's light is bright while its note sounds and dim when it rests.

With Z up (stopped), the four lights show the chance of each step in that half: brighter is likelier, and a rest is
dark. The picked step flashes in time with the tempo (or the clock in Pulse In 1): on every beat for every loop, every
other beat for loop 1 of 2 or loop 2 of 2, every fourth beat for loop 1 of 4. While playing, turning X or Y with Z up
shows the same view, so you can watch every step brighten or fade.

Turning X for a step's pitch, or Main to transpose, shows the scale degree: one light for i, two for ii, up to six
for vi, and none for vii. It starts again in each octave.

Turning other knobs shows their setting as a bar for a second. Direction uses the four lower lights instead, one per
choice (backwards, ping-pong, random, forwards, in reading order), with the chosen one bright.

## The 16-step version

Everything works the same, with twice as many steps:

- Main picks steps 1 to 16, and sets the loop length from 1 to 16 while playing.
- The chance offset slides by up to eight steps either way.
- The top two lights show which group of four you're in: left on for 1 to 4, right on for 5 to 8, left on and right
  dim for 9 to 12, left dim and right on for 13 to 16.
- Ping-pong plays each end twice, so a full ping-pong loop is 32 steps.

Both versions share the saved sequence. The 8-step version plays the first 8 steps of a 16-step sequence and keeps
the rest for when you switch back (then turn the loop length back up to hear them).

## Recommended patches

Two starting points: one voice first, so you can hear what the chances do, then a second voice that plays
the notes the first one skips.

### One voice (start here)

![The one-voice patch](patch_1voice.png)

| | Cable |
|---|---|
| Pitch | 1. **CV Out 1** to the top oscillator's **Pitch** |
| Start each note | 2. **Pulse Out 1** to the bottom Slope's **input** |
| Note length | 3. **Audio Out 1** to the bottom Slope's **CV** input |
| Sound | 4. Top oscillator's **square** to the top filter's **input** |
| Shape | 5. Bottom Slope's **output** to the top filter's **FM** |
| Out | 6. Top filter's **low-pass** to **Mix 1** |

Set the bottom Slope to **Falling** (shape switch up), not looping (Loop switch in the middle), with its knob at
**12 o'clock**. Turn the top filter's cut-off fully anticlockwise and its FM fully clockwise. Tune the oscillator to
taste.

Each note starts with a pulse, and Audio Out 1 tells the Slope how long that note should ring. Turning the Slope's
knob makes every note longer or shorter.

With this patch, a step that doesn't play is a **rest**: silence. Those gaps are what make each loop different, so
this is the best way to hear what the chances are doing.

### Two voices

![The two-voice patch](patch_2voice.png)

Once you know how the chances sound, add a second voice. Voice 2 plays the steps that voice 1 skips, each with its
own note and length, so the gaps become a second melody answering the first. Patch 1 to 6 as above, then:

| | Cable |
|---|---|
| Pitch | 7. **CV Out 2** to the bottom oscillator's **Pitch** |
| Start each note | 8. **Pulse Out 2** to the top Slope's **input** |
| Note length | 9. **Audio Out 2** to the top Slope's **CV** input |
| Sound | 10. Bottom oscillator's **square** to the bottom filter's **input** |
| Shape | 11. Top Slope's **output** to the bottom filter's **FM** |
| Out | 12. Bottom filter's **low-pass** to **Mix 2** |

Set the top Slope and bottom filter the same way as the first voice. Voice 2 an octave down works well. With two
voices, every step plays somewhere: turning the chances moves notes between the voices.

## Credits

Designed by Joe Hedinger. Code and documentation written with Claude (Anthropic), AI-assisted. The patch diagrams use
Music Thing Modular's Workshop System panel artwork.

**Why the name Tyche?** Because Tyche is the Greek goddess of chance, fortune and the whims of fate (both positive and
negative). And why card 258? Because 258 Tyche is an asteroid named after her, discovered in 1886.

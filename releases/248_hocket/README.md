Play a melody into it from a sequencer and it comes back as a hocket: the notes shared
out among four voices, one at a time, in runs, at random within limits, or in a pattern
you write out note by note.

Everything is set up in the **web editor** and stored as **12 presets** on the card. On
the card you just play, stop and choose a preset.

---

## Basics

**Patch:** sequencer pitch → **CV In 1**, sequencer gate → **Pulse In 1**. A keyboard
works too: set Pulse In 1 to *Keyboard gate* in the editor. With nothing in Pulse In 1 the
card plays one note per beat at the internal tempo (set in the editor), reading the pitch
on each beat.

<img src="images/patch.svg" width="600" alt="Hocket setup">

| Output                 | Voice (default: *Two CV + two synth*)     |
| ---------------------- | ----------------------------------------- |
| CV Out 1 + Pulse Out 1 | Voice I                                   |
| CV Out 2 + Pulse Out 2 | Voice II                                  |
| Audio Out 1            | Voice III (built-in synth)                |
| Audio Out 2            | Voice IV (built-in synth)                 |

Each voice holds its last pitch while the others play.

**Z switch:** Up = play · Middle = stop · Down = choose a preset (only works while stopped).

**Choosing a preset:** stop (Z Middle), then hold **Z Down** and turn **Main**. The LEDs
show the preset; let go of Z to keep it. Main does nothing until you turn it.

**Pulse In 2:** starts the hocket again from the top: the next note goes to the start of
the order or pattern. Patch a sequencer's reset or first-step output here to keep the
hocket in step with a looping sequence.

**Reading the LEDs:** presets 1–6 are one LED lit (LED 1 … LED 6); presets 7–12 are all lit
except one (not 1 … not 6). At power-on the LEDs show the active preset, then the firmware
version in binary (v0.2 = LED 2). **While playing:** LEDs 1–4 light while Voices I–IV are
sounding; LED 5 flashes for each incoming note; LED 6 stays on while a clock is coming in.
X and Y aren't used.

## Distributing the notes

### Runs

Each voice takes a run of consecutive notes, then hands the line on.

**Length of each run**

- **Fixed** — every run 1–16 notes long. 1 sends each note to a different voice.
- **Random** — each run a new random length between two limits (e.g. 1–3).
- **A pattern of lengths** — up to 8 lengths, used in turn (e.g. 3 2 1). When the list
  and the order are different lengths, the two cycles turn against each other.

**Order of the voices** — up to 8 entries, each Voice I–IV. Leave a voice out for fewer
voices (I II = a two-voice hocket); list one twice to favour it.

- **In order** — round the order again and again.
- **Back and forth** — I II III IV III II I II …
- **Random, never twice running** — a random voice from the order, never the one that
  has just played.
- **Random** — a random voice from the order; repeats make longer runs.
- **Shuffled** — every entry once per round, in a new order each round.

### Pattern

Write it out: up to 32 entries, one per incoming note — a voice, **–** (rest: nobody plays
it) or **T** (tutti: everyone plays it). The pattern goes round and round. In the editor,
click the boxes or type it, e.g. `1 2 1 2 3 4 T -`.

### Gates

- **As played** — each voice's gate follows the incoming gate.
- **Legato** — a voice holds its note until the next note comes in, whichever voice plays it.
- **Sustain** — a voice holds its note until its own next turn, so notes ring over each
  other and build chords.

Two notes in a row on the same voice get a 2 ms gap so envelopes start again.

### Chance

A preset that uses randomness can make **a new sequence every Play**, or **the same
sequence every Play** (choose a sequence number, 1–9999). The editor shows the first 48
notes of the preset as it will play.

### Voices

Each voice can be transposed by up to ±24 semitones.

## Outputs, and the two-gate problem

The card has two Pulse Outs, so only two voices can have a gate. The editor offers:

- **Two CV + two synth** (default) — as in the table above. The synth sound can be Sine,
  Recorder, Shawm or Pluck.
- **Four CV** — Voices III and IV come out of the Audio Outs as pitch CV (they are
  DC-coupled). III and IV have no gate of their own, so use them on sounds that are always
  on (each moves only on its turn, a hocket of changes), or set the Pulse Outs to triggers.
  Each audio out needs calibrating once (below).

**Pulse Outs** can be **Voice I & II gates** (default) or **Triggers**: Pulse Out 1 fires
(10 ms) on every note that sounds, whichever voice plays it; Pulse Out 2 fires each time
the hocket moves to another voice.

## Web editor

1. Connect the card to your computer by USB and open the editor in **Chrome or Edge**.
2. Click **Connect to card** and allow MIDI (including SysEx).
3. Click a preset to edit it. Changes are sent straight away and stored once the card is
   stopped, so editing never interrupts playing.
4. **Make active on card** switches the card to that preset (only while it's stopped).

The editor also sets the outputs, Pulse In 1 mode and internal tempo, saves and loads all
12 presets as a file, and restores the factory presets.

**The Score:** while connected, the bottom of the page writes out what the card plays: the
incoming line (*Cantus*), each note coloured by the voice that took it, above the four
voices. **Save MIDI** writes the take with one track per voice. Whenever the card is
connected by USB, each voice also goes out as MIDI notes on channels 1–4 (port "Hocket").

## Factory presets

| Preset | LEDs | Name | Settings |
| --- | --- | --- | --- |
| 1 | LED 1 | Alternate | Runs of 1, I II III IV |
| 2 | LED 2 | Pairs | Runs of 2 |
| 3 | LED 3 | Threes | Runs of 3 |
| 4 | LED 4 | Two voices | Runs of 1, I II |
| 5 | LED 5 | Ping-pong | Runs of 1, back and forth |
| 6 | LED 6 | Shuffle | Runs of 1, shuffled |
| 7 | not 1 | Random 1-3 | Random runs 1–3, random voice never twice running |
| 8 | not 2 | Random 1-6 | Random runs 1–6, random voice; III down, IV up an octave |
| 9 | not 3 | Runs 3-2-1 | Lengths 3 2 1 against four voices |
| 10 | not 4 | Fibonacci | Lengths 1 1 2 3 5, order I III II IV |
| 11 | not 5 | Hoquetus | Pattern: I II I II III IV III IV I III II IV T – T – |
| 12 | not 6 | Sparse | Pattern with rests, legato |

## Calibrating

**CV In 1** (do this first): patch **CV Out 1 → CV In 1**, hold **Z Down** and power on;
keep holding until the LED bar starts. The bar fills over about 4 s. All six LEDs lit =
saved; LEDs 1 + 6 blinking = failed (check the patch), the previous calibration is kept.

**Audio Outs** (for *Four CV*): stop the card, patch **Audio Out 1 → CV In 1** and press
*Calibrate Audio Out 1* in the editor (about 4 s); then the same for Audio Out 2.

Repatch your sequencer afterwards.

## Credits

**Firmware** The firmware for this card was written with Claude (Anthropic), using Claude Code and ChatGPT (OpenAI). The card's concept, musical design and behaviour, and its testing on hardware, are by James Saunders.
**Hardware & framework** Music Thing Modular Workshop System Computer and the ComputerCard library — Tom Whitwell / Music Thing Modular; ComputerCard by Chris Johnson. The whole card is built on this. (MIT-licensed, header-only.) Raspberry Pi Pico SDK / RP2040 — Raspberry Pi Ltd.

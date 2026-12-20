# TRUNK LINE

A telephone / phone-phreak card for the **Music Thing Modular Workshop Computer**.

TRUNK LINE turns dialling into rhythm, tone and voltage at once. It plays rotary
pulse trains, DTMF keypad pairs, MF blue-box tones, Netherlands call-progress
tones, North American / ITU Special Information Tones, 2600 Hz trunk bursts,
guard tones and red-box coin tones. It also simulates a whole call: dial tone,
dialling, ringback, answer, busy, reorder and "not in service". Your last 10
dialled digits are remembered for the next LINE call, and an optional USB stick
of root-folder WAV files can answer the phone with a short voice clip.

> **Sound-only instrument.** There is no line interface, transformer or hook
> relay. Never patch this card to a live PSTN telephone line. Blue boxing was
> illegal, and in-band signalling no longer works anyway. Everything here is
> musical imitation; no telephone connection is needed or supported.

A USB keyboard or a USB sample stick is optional (Rev 1.1 or later Workshop
Computer required for USB host mode; the single socket takes **one or the
other**, not both). **The card is fully playable with nothing plugged in.**

**In a hurry?** See [QUICK-REFERENCE.md](QUICK-REFERENCE.md) for a one-page
cheat sheet. This README is the full guide.

---

## How TRUNK LINE works

Treat the panel like a telephone, not a menu:

| Switch | What it means |
|---|---|
| **Middle (rest)** | **DIAL mode** Choose a digit and signalling style with the knobs, then tap Down to dial it. |
| **Up** | **LINE mode / handset lifted.** The call starts immediately: dial tone → last-10-dialled number (or 867-5309 until 10 stored) → selected outcome. Lower the lever to hang up and return to DIAL. |
| **Down (momentary)** | **dial the selected digit**. No long-press functions. |

The three knobs are **always absolute** — what you see is what you hear. There
is no knob catch-up or stored-page state: switching pages immediately applies
the knobs' current physical positions.

### Three signalling worlds (DIAL page)

Knob **X** on DIAL chooses the type of dialing mechanism; LED 0 / 2 / 4 on the left column always
show which one is active:

| World | X position | What it does |
|---|---|---|
| **DTMF** | 0–20 % (LED 0) | Standard keypad tone pair, e.g. 1 = 697 + 1209 Hz |
| **MF** | 20–40 % (LED 2) | Blue-box pair, e.g. 1 = 700 + 900 Hz |
| **Pulse** | 40–100 % (LED 4) | Rotary break pulses, 6–12 pps mapped across the upper 60 % |

A dial gesture produces one signalling world plus shared outputs:

- **Rhythm:** in pulse mode, `Pulse Out 1` fires N active-high break pulses
  (0 = 10 pulses) and clicks appear on `Audio Out 2`.
- **Tone:** in DTMF/MF mode, `Audio Out 1` gates the pair for that digit.
- **Voltage:** `CV Out 1` updates to a chromatic 1 V/oct note; `CV Out 2` reads
  2 V while dialling.
- **Clicks:** every dial event clicks on `Audio Out 2`, also mixed into Out 1.

### The two audio outputs

| Output | Carries | Patch it to… |
|---|---|---|
| **Audio Out 1** | The **line**: DTMF/MF pairs, 425 Hz progress tones, SIT, handset audio, quiet hum/hiss, clicks | Mixer, filter, delay — "what the phone sounds like" |
| **Audio Out 2** | The **mechanical / phreak bus**: rotary clicks and thump, red-box coin bursts, 2600 Hz + guard tone | Percussion, a different effects chain, spring reverb |

### Signal flow

```
  Switch / Main / X / Y          CV In 1/2, Pulse In 1/2
  Audio In 1/2                   USB keyboard or sample stick (optional, host-only)
            \                          /
              +----> TRUNK LINE <----+
                     engine (48 kHz)
                    /       |        \
           Audio Out 1   Audio Out 2   CV Out 1/2, Pulse Out 1/2
             (line)     (mechanical/        (digit / state /
                          phreak bus)        break pulses / events)
```

### The noise / Line Character

- **Unpatched inputs are silent.** Audio In 1 and Audio In 2 are gated by jack
  detection both in the engine and firmware; floating ADC noise cannot leak in.
- **DIAL idle is silent.** No hum or hiss is generated at rest on DIAL.
- **LINE call background is deliberately subtle.** Knob **Y** is the shared
  line-character macro:
  - Fully **counter-clockwise**: clean, wide-band, dry, base clicks.
  - Turning **clockwise**: narrows toward 300–3400 Hz, adds a very quiet 50 Hz
    hum, slow ~2 % level drift and a faint band-limited hiss (quiet old-line
    bed, not loud white noise), and makes clicks slightly stronger.

---

## Quick start

1. Flash `trunk_line.uf2` (hold BOOTSEL, connect USB, release, copy `.uf2` to
   `RPI-RP2`).
2. **Default / DIAL:** leave the switch in the **Middle** (rest) position. The
   card is silent and ready. Turn **Main** to choose a digit (1–9, 0), **X** to
   choose DTMF / MF / pulse (watch LEDs 0 / 2 / 4), and tap **Down** to dial.
   Each tap dials once.
3. **LINE:** push the switch **Up**. The card lifts the handset and starts a
   call immediately: 1 s of 425 Hz dial tone, then your last 10 dialled DIAL
   digits with their recorded signalling (or 867-5309 in standard touch-tone
   until 10 digits have been dialled), then the **Main** outcome. With Main near
   the centre the outcome is **answer** (40–60 % travel); sweeping left gives
   busy / no-answer / reorder, right gives SIT-no-circuit / SIT-vacant. On an
   answered call with nothing patched into Audio In 1, a USB stick clip answers
   if one is available. Turn **Main** while Up to change the outcome: the call
   restarts from dial tone after a short debounce. Turn **X** for ringback
   cadence / patience. Push the switch back to **Middle** to hang up and return
   to DIAL.
4. **Listen:** Audio Out 1 is the line; Audio Out 2 is the mechanical/phreak
   bus. `CV Out 2` steps 0 / 1 / 2 / 3 / 4 / 5 V for on-hook / dial tone /
   dialling / ringing / answered / failed.
5. **Optional USB keyboard:** plug a USB keyboard into the Workshop Computer. `7`
   plays DTMF 7, `Shift+7` plays MF 7, `Ctrl+7` plays seven rotary pulses.
   Typed digits fill a 16-digit number buffer; `Enter` dials the buffer or places
   a call, `Backspace` deletes the last digit, `Esc` clears it, and `Space` tap
   is a hook flash. (A sample stick replaces the keyboard on the shared socket.)

6. **Optional answer clips:** put uncompressed 16-bit PCM WAV files in the
   **root** of a FAT32/exFAT USB stick instead of a keyboard. On an answered
   call with Audio In 1 unpatched, `0.wav`–`9.wav` play according to the called
   number's last digit, otherwise a random root WAV answers. See
   [Answer clips from a USB stick](#answer-clips-from-a-usb-stick).

---

## Panel reference

### Switch

| Position | Page / action |
|---|---|
| **Middle** | **DIAL** mode. Knobs are live immediately; tapping **Down** dials the selected digit. |
| **Up** | **LINE** mode. Lever lifted = off-hook; a call starts at once. Lowering to Middle hangs up and returns to DIAL. |
| **Down** | Momentary dial button on DIAL only. A Down press reached while crossing down from Up is ignored, so lowering the lever can never dial a stray digit. |

There is **no idle auto-exchange call** and **no long-press gesture**. Default
pulse standard is **EU 33/67**; keyboard `t` toggles EU ↔ US 39/61.

### DIAL page (switch Middle)

| Control | Function |
|---|---|
| **Main** | Digit: **1–9, 0** (ten evenly spaced zones) |
| **X** | Protocol/pulse-rate bands: **0–20 % DTMF**, **20–40 % MF**, **40–100 % pulse**, rate 6–12 pps across the upper band |
| **Y** | Shared line-character macro |
| **Down tap** | Dial the selected digit (if armed) |
| **CV In 1** | Patched: overrides Main digit, quantised over 0…+5 V into 10 zones: 1–9, 0 |
| **CV In 2** | Pulse band only: dial-rate offset ±3 pps (positive = faster) |
| **Pulse In 1** | Patched high = armed, low = disarmed. Unpatched = armed by default (keyboard `Space` hold toggles) |
| **Pulse In 2** | Confirmed rising edge dials the currently selected digit (appends to the rolling last-10 memory) |
| **Audio In 1** | Muted on DIAL; the answering-line input opens only on LINE when an answer outcome reaches ANSWERED. If unpatched at answer, a USB stick clip can answer instead |
| **Audio In 2** | Muted on DIAL; on LINE it is blended as a subtle background texture at very low level, scaled by Y (silent at Y=0) |

One signalling world per gesture plus shared outputs: DTMF/MF gates the tone
pair on Audio Out 1; pulse fires the break train on Pulse Out 1. Every dial
event updates CV Out 1, pulses CV Out 2 at 2 V, emits clicks on Audio Out 2 and
mixes those clicks into Audio Out 1.

### LINE mode (switch Up)

| Control | Function |
|---|---|
| **Main** | Call outcome: central 40–60 % = **answer**; left of it: busy (0–20 %), no-answer (20–30 %), reorder (30–40 %); right of it: SIT-no-circuit (60–80 %), SIT-vacant (80–100 %). Changing it restarts the call from dial tone after ~200 ms, so sweeping the knob auditions outcomes cleanly |
| **X** | Ringback cadence / patience. Low: 1 s on/off, 2-ring patience. Centre: ~1.5 s on/off, 4 rings. High: 2 s on/off, 8 rings. Answer opens after 3 ring cycles |
| **Y** | Shared line-character macro |
| **CV In 1** | Ignored on LINE |
| **CV In 2** | Global tuning offset ±200 cents on all generated tones (handset untouched) |
| **Pulse In 1** | Patched high = off-hook, low = on-hook override; unpatched follows the lever (Up = off-hook) |
| **Pulse In 2** | Ignored on LINE |
| **Audio In 1** | Answering-line voice/audio: muted during dial tone, dialling, ringback, busy, reorder, SIT, silence, flash and on DIAL; opens only once an answer outcome reaches ANSWERED, filtered by Y. When unpatched, an answer clip from the USB stick plays instead (if available) |
| **Audio In 2** | Subtle external noise/hum bed on an active LINE call (muted on DIAL/on-hook), heavily attenuated and scaled by Y: Y=0 is completely clean; turning Y up blends it into the background |

Call behaviour:

- **Starting:** lever Up → dial tone (425 Hz) for 1 s → dial the stored
  last-10 digits with their recorded protocols (or 867-5309 in standard DTMF
  until 10 DIAL digits have been collected) → selected outcome. `CV Out 2`
  reads 1 V, 2 V, then the outcome voltage.
- **Last-10-dialled memory:** every digit dialled on DIAL (panel Down, Pulse In
  2, or a keyboard digit) is appended to a rolling 10-slot array together with
  its protocol; pulse digits also remember their dial rate and EU/US standard.
  LINE replays all 10 in order once the array is full, and falls back to
  867-5309 before that. The keyboard `Esc`/`Backspace` buffer is separate.
- **answer:** ringback for 3 cycles (cadence from X, always between 1 s and
  2 s on/off so it never sounds like the faster busy/reorder tones), then answer
  click. If Audio In 1 is
  patched, the handset opens as before; if it is unpatched and a USB sample
  stick is mounted, a root-folder WAV clip plays once through the Y line
  character. Stays open until you lower the lever (or keyboard `Esc`).
- **no-answer:** ringback until the patience count expires, then auto hang-up.
- **busy:** 425 Hz 0.5 s on / 0.5 s off immediately after the digits; auto
  hang-up after ~10 s.
- **reorder:** 425 Hz 0.25 s on / 0.25 s off, loops until hang-up.
- **SIT-no-circuit / SIT-vacant:** three rising tones immediately, then silent
  off-hook until hang-up.
- **After busy / no-answer auto hang-up** the line stays quietly on-hook while
  the lever remains Up. Lower to Middle and raise to Up again to call again; if
  you turn Main to a new outcome while still Up, that also starts a fresh call
  from dial tone.
- **Hanging up:** lowering the lever to Middle hangs up and returns to DIAL.
  Switching away from LINE always hangs up and clears the sequencer.
- **Hook flash:** with a keyboard, `Space` tap while off-hook drops the line
  for 100 ms, fires Pulse Out 2, mutes the line, and resumes; `CV Out 2` reads
  0 V during the flash. The panel Down switch does not flash.

### Jacks

| Jack | Function |
|---|---|
| **Audio Out 1** | Full line: DTMF/MF pairs, call-progress tones, SIT, handset / USB answer clip, quiet hum/hiss, clicks |
| **Audio Out 2** | Mechanical / phreak bus: rotary clicks + thump, red-box coin bursts, 2600 Hz + guard tone |
| **CV Out 1** | Chromatic 1 V/oct note: 1=C4 (MIDI 60) … 0=A4 (69), KP1=A♯4 (70), KP2=B4 (71), ST=C5 (72), DTMF A–D=C♯5…E5 (73–76). Holds last note; starts at C4 |
| **CV Out 2** | LINE: 0 V on-hook, 1 V dial tone, 2 V dialling, 3 V ringing, 4 V answered, 5 V failed (busy/reorder/SIT/silence). DIAL: 2 V during a dial gesture, 0 V idle |
| **Pulse Out 1** | Idle low; active-high break pulses. N pulses per digit (0 = 10). EU 33 % make / 67 % break; US 39 % make / 61 % break; 6–12 pps with deterministic ±1–5 % human jitter |
| **Pulse Out 2** | ~2 ms trigger on line events: off-hook, digit complete, flash, answer, hang-up, SIT start |

Normalisation-probe handling: Pulse In 1 levels are confirmed for ~1 ms;
Pulse In 2 edges are confirmed for ~1 ms and ignored during a 20 ms window
around plug/unplug. Audio In 1/2 are additionally gated by `Connected()` in
the engine and zeroed in firmware, so unpatched jacks are silent.

### LEDs

The LED grid is two columns of three (`0 1 / 2 3 / 4 5`):

| LED | Meaning |
|---|---|
| **0** (left) | DTMF protocol selected |
| **2** (left) | MF protocol selected |
| **4** (left) | Pulse protocol selected |
| **1** (right) | **DIAL page active** (solid; slow blink if patched Pulse In 1 disarms it) |
| **3** (right) | **LINE page active**: solid on-hook/answered/dialling; slow blink dial tone/ringing; fast blink failure/SIT |
| **5** (right) | USB keyboard connected |

Exactly one left-column LED shows the current protocol. Exactly one right-column
page LED shows DIAL vs LINE. Protocol follows the physical X knob on DIAL; on
LINE it follows the active call — the recorded protocol of the stored number or
keyboard buffer call, or standard DTMF for the default 867-5309 call.

---

## Guided recipes

### 1. Dial as clock

1. Switch **Middle** (DIAL).
2. Turn **X** into the upper 60 % pulse band: lower = slower (6 pps), higher =
   faster (12 pps). LED 4 (left column) lights.
3. Set **Main** to digit **4**; tap **Down**. You get four break pulses on
   **Pulse Out 1** and clicks on **Audio Out 2**.
4. Patch **Pulse Out 1** to a percussion voice or clock. Turn Main to 4, 4, 2,
   9 and tap Down between digits.
5. Sweep **X** in the pulse band to change rate; deterministic jitter adds human
   unevenness. Keyboard `t` switches EU/US pulse ratio.

### 2. Dial as pitch

1. Switch **Middle** (DIAL); choose DTMF, MF or pulse with **X**.
2. Patch **CV Out 1** to a VCO (1 V/oct). Dial digits with Main + Down, or patch
   **CV In 1** + **Pulse In 2** to sequence: CV In 1 chooses the digit (10 zones
   over 0…+5 V), each Pulse In 2 edge dials it.
3. Notes are chromatic: 1 = C4 (0 V relative to MIDI 60), 2 = C♯4, … 0 = A4.
   Keyboard KP1/KP2/ST/A–D extend the ladder.
4. **CV Out 2** is 2 V during a dial gesture, usable as a gesture envelope.

### 3. Tone pairs and call states as material

1. Push the switch **Up** (LINE). Set **Main** to an outcome (try answer or
   busy); the call starts immediately. Turn Main to audition another outcome —
   the call restarts from dial tone after ~200 ms.
2. Patch **Audio Out 1** to a resonant filter/VCO or delay and **CV Out 2** to
   filter cutoff. Dial tone (1 V) → DTMF digits (2 V) → ringback (3 V) → answer
   (4 V) or failure (5 V) becomes an arrangement.
3. Lower the lever to Middle to hang up and return to DIAL.

### 4. Handset / telephone-voice processor

1. Switch **Middle**, then push **Up** (LINE) to lift the handset and start the
   call; set **Main** to **answer**.
2. Patch a voice or radio into **Audio In 1**. It is muted through ringback and
   opens only when the answer outcome actually reaches ANSWERED, filtered by
   **Y**. (Leave Audio In 1 unpatched and a USB answer clip plays instead.)
3. Set **Y** clockwise for narrow telephone band, quiet hum/hiss, drift and
   slightly stronger clicks; patching noise/hum into **Audio In 2** adds a
   subtle textured bed scaled by Y (Y=0 stays clean). Patch **Audio Out 1** to
   mixer/effects.
4. Lower the lever to Middle to hang up (or with a keyboard, `Space` tap for a
   brief 100 ms flash while off-hook).

### 5. SIT motif

- With a keyboard, press **F1–F8** for the eight North American SIT codes, or
  **F9** for the looping ITU SIT (950 / 1400 / 1800 Hz). Any other key or `Esc`
  stops the F9 loop.
- On the panel alone, push the lever **Up** and choose **SIT-no-circuit** or
  **SIT-vacant** with **Main**; after dial tone and digits, the three rising
  tones play once, then the line holds silence until you lower the lever.
- Patch **Audio Out 1** to filter/delay; transpose with **CV In 2** on LINE
  (±200 cents).

### 6. 2600 Hz as an instrument

1. With a keyboard, press `g` to toggle the 3500 Hz guard tone under 2600 Hz
   bursts (it only sounds during a 2600 burst).
2. Press `h` for a 1.0 s 2600 Hz burst on **Audio Out 2** (not Out 1).
3. Patch **Audio Out 2** into a spring reverb or long-feedback delay. Red-box
   coin bursts (`n` nickel, `d` dime, `q` quarter) also appear on Out 2.

### 7. Type and replay a number (keyboard)

1. With a USB keyboard, type digits, e.g. `1` `2` `3`. Each sounds immediately
   and appends to the 16-digit buffer. Use `Shift+digit` for MF or `Ctrl+digit`
   for pulse; the buffer remembers the protocol of the keys you typed.
   `Backspace` deletes the last digit; `Esc` clears the buffer.
2. On **DIAL**, press `Enter` to play the buffered digits in their recorded
   protocol, followed by MF ST (ST alone if the buffer is empty).
3. On **LINE**, press `Enter` to place a call with the buffered number in its
   recorded protocol (or the rolling last-10/default number if the buffer is
   empty), using the selected outcome.
4. The buffer is a keyboard-only number field: panel Down taps and Pulse In 2
   gestures dial live but do not add to it. It stays intact after a call or
   hang-up so you can press `Enter` again; clear it with `Backspace` or `Esc`.

---

## Answer clips from a USB stick

The same USB-C host socket used by the optional keyboard can take a FAT32 or
exFAT USB stick of short answer recordings instead. **Keyboard and sample stick
are mutually exclusive:** the card hosts one device at a time, with no hub.

- Copy **uncompressed 16-bit PCM WAV files** (mono or stereo, 1–192 kHz) into the
  **root directory** of the stick. Subfolders are ignored.
- Name clips **`0.wav`** through **`9.wav`** to choose them by the called
  number's last digit. The files are matched case-insensitively (`9.wav` or
  `9.WAV`).
- Any other root `.wav` files form the random fallback pool. If no `d.wav`
  matches the called last digit, the card picks randomly from **all** root WAV
  files, avoiding an immediate repeat when more than one file exists.
- The default `867-5309` call ends in **9**, so `9.wav` is its match (or the
  random pool if `9.wav` is absent). Keyboard `Enter` buffer calls use the last
  digit of the buffer.
- Clips play **once** when a LINE call with the **answer** outcome reaches
  ANSWERED, and only if **nothing is plugged into Audio In 1**. If Audio In 1 is
  patched, its external voice/audio opens as usual and the clip is skipped.
  Plugging Audio In 1 during playback stops the clip for that call.
- The clip runs through the same Y line-character chain as Audio In 1 (bandwidth,
  hum, drift, hiss), is muted during a hook flash, and stops on hang-up or an
  outcome restart. It is heard on **Audio Out 1** only.
- The clip is requested only when an answered call starts; if the stick is
  inserted mid-call after the answer it may still be picked up, but removing and
  re-inserting the stick during the same answered call does not restart a clip.
- Root filenames are cached when the stick mounts (up to 32 WAV files, names up
  to 63 characters); reinsert the stick after changing its files. Unsupported or
  missing files simply mean silence after answer.
- With a stick plugged in, the USB keyboard is not available (the keyboard
  returns when the stick is removed and the keyboard is plugged back in).

## USB keyboard (optional)

USB **host** on core 0; 48 kHz audio engine on core 1. Only new key-down edges
are acted on, so auto-repeat is ignored; Space uses press/release timing. The
computer must be a Rev 1.1 or later Workshop Computer (and no sample stick may
share the socket).

| Keys | Action |
|---|---|
| `0`–`9` | DTMF pair (+ CV), sounds immediately, appends to the 16-digit buffer |
| `Shift` + `0`–`9` | MF pair (+ CV) |
| `Ctrl` + `0`–`9` | rotary pulse train (+ CV) |
| `Shift` + `a`–`d` | DTMF fourth column A/B/C/D (1633 Hz) |
| `k` / `Shift`+`k` | MF KP1 / KP2 |
| `s` | MF ST (end of digits) |
| `Enter` | On DIAL: dial the buffered digits, then MF ST (ST alone if the buffer is empty). On LINE: place a call — buffered digits in their recorded protocol, or the stored last-10/default number if the buffer is empty — with the selected outcome |
| `Backspace` | Delete last buffered digit |
| `Esc` | Clear buffer, hang up (on LINE latches on-hook while lever stays Up), cancel SIT loop |
| `Space` tap (<300 ms) | Hook flash when off-hook on LINE |
| `Space` hold (≥300 ms, on release) | Toggle arm/disarm on DIAL only (no-op while Pulse In 1 is patched); the lever is the hook on LINE |
| `h` | 1.0 s 2600 Hz burst on Audio Out 2 |
| `g` | Toggle 3500 Hz guard tone at −12 dB under 2600 bursts |
| `n` / `d` / `q` | Red-box nickel (66 ms) / dime (2×66 ms) / quarter (5×33 ms with gaps) on Audio Out 2 |
| `f` | Cycle LINE outcome (same restart debounce as Main) |
| `t` | Toggle EU/US pulse standard |
| `F1`–`F8` | North American SIT codes (see table below) |
| `F9` | ITU SIT loop 950 / 1400 / 1800 Hz, 330 ms each, ~1 s silence, repeating until another key/Esc |

Keyboard modifiers select a protocol layer **regardless of the panel X band**:
plain = DTMF, Shift = MF, Ctrl = pulse. Panel gestures use the DIAL X band.
KP/ST always use MF. Typed digits append only 0–9 to the buffer; KP/ST/A–D play
immediately without changing the buffer. Panel Down taps and Pulse In 2 gestures
also dial without modifying the buffer. The LINE page's automatic call uses the
rolling last-10 dialled memory (replaying each digit's recorded protocol) once
all 10 slots are filled, and otherwise dials 867-5309 in standard DTMF; keyboard
buffer calls in LINE use the buffer's recorded protocol.

Note the plain-letter shortcuts: lowercase `d` is the red-box dime, while
`Shift+d` is DTMF D; `Shift+a`–`Shift+c` are DTMF A–C. `k`, `s`, `h`, `g`, `n`,
`q`, `f` and `t` are plain lowercase keys (except `k`, where Shift selects
KP2). `p` and `l` are unassigned.

### Typed-number buffer

The 16-digit buffer is purely a keyboard convenience: typed digits append and
record their protocol (plain = DTMF, Shift = MF, Ctrl = pulse), `Backspace`
deletes, `Esc` clears (and hangs up / cancels SIT), and `Enter` plays it or
places a call. It persists across calls and hang-ups until edited or cleared.
It is separate from the rolling last-10-dialled memory, which records every DIAL
digit (panel, Pulse In 2 or keyboard) and feeds the automatic LINE call once 10
digits are stored. There is no flash storage and no save/recall slots.

### SIT codes

North American SIT: three sequential tones, third always 1776.7 Hz / 380 ms.
F1–F8 combine first {913.8, 985.2 Hz} × second {1370.6, 1428.5 Hz} × short/long
{274 ms, 380 ms} (first two segments; third 380 ms), in lexicographic order:

| Key | Tone 1 | Tone 2 | Tone 3 |
|---|---|---|---|
| **F1** | 913.8 Hz / 274 ms | 1370.6 Hz / 274 ms | 1776.7 Hz / 380 ms |
| **F2** | 913.8 Hz / 380 ms | 1370.6 Hz / 380 ms | 1776.7 Hz / 380 ms |
| **F3** | 913.8 Hz / 274 ms | 1428.5 Hz / 274 ms | 1776.7 Hz / 380 ms |
| **F4** | 913.8 Hz / 380 ms | 1428.5 Hz / 380 ms | 1776.7 Hz / 380 ms |
| **F5** | 985.2 Hz / 274 ms | 1370.6 Hz / 274 ms | 1776.7 Hz / 380 ms |
| **F6** | 985.2 Hz / 380 ms | 1370.6 Hz / 380 ms | 1776.7 Hz / 380 ms |
| **F7** | 985.2 Hz / 274 ms | 1428.5 Hz / 274 ms | 1776.7 Hz / 380 ms |
| **F8** | 985.2 Hz / 380 ms | 1428.5 Hz / 380 ms | 1776.7 Hz / 380 ms |

- **LINE SIT-no-circuit:** 985.2 / 380, 1428.5 / 380, 1776.7 / 380 ms.
- **LINE SIT-vacant:** 985.2 / 380, 1370.6 / 274, 1776.7 / 380 ms.
- **F9 ITU SIT:** 950 / 1400 / 1800 Hz, 330 ms each, ~1 s silence, repeating.

### Tone vocabulary quick table

| Family | Frequencies |
|---|---|
| **DTMF** | Rows 697, 770, 852, 941 Hz; columns 1209, 1336, 1477, 1633 Hz |
| **MF** | 700, 900, 1100, 1300, 1500, 1700 Hz; KP1 = 1100+1700, KP2 = 1300+1700, ST = 1500+1700 |
| **NL line tones** | 425 Hz: dial continuous; busy 0.5 s on/off; reorder 0.25 s on/off; ringback via X cadence/patience |
| **2600 Hz / guard** | 2600 Hz burst; optional 3500 Hz guard at −12 dB |
| **Red box** | 1700 + 2200 Hz |

---

## Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| **A knob seems dead after switching pages** | There is no knob pickup any more. Knobs are absolute on both pages; check the right page (Middle = DIAL, Up = LINE) and the LED column. |
| **Down does not dial** | Down dials only from a rested DIAL page (switch Middle). If the card was in LINE and you pushed the lever down from Up, it hangs up/returns to DIAL and ignores that crossing press. Check Pulse In 1: patched low disarms DIAL (LED 1 blinks). |
| **The card stays silent on DIAL** | Expected: there is no idle auto-exchange loop, DIAL is silent until you dial, and patched audio inputs stay muted on the DIAL page. Idle background hum/hiss only exists on an active LINE call. |
| **LINE call runs very long / slow** | After 10 DIAL digits the automatic lever call replays them with their recorded protocols, so a stored rotary digit is intentionally slow (800 ms between digits). Before 10 digits it dials 867-5309 in standard DTMF. A keyboard `Enter` places the typed buffer with its recorded protocol instead. Use `Esc` to clear only the keyboard buffer, not the last-10 memory. |
| **USB stick clip does not answer** | Check the stick is FAT32/exFAT, files are uncompressed 16-bit PCM WAV in the **root** (not a subfolder), names are `0.wav`–`9.wav` for a digit match or any `.wav` for the random pool, and Audio In 1 is unpatched. The stick must be inserted before power-up/mount and rescanned by replugging after file changes. A keyboard and the stick cannot share the USB socket. |
| **USB keyboard stops working when a stick is plugged in** | Expected: the single USB host socket takes either the keyboard or the sample stick. Remove the stick to use the keyboard again. |
| **LINE goes silent after dial tone / digits / ringback** | Check **Main**: its physical position chooses the outcome. Centre (40–60 %) = answer; left = busy/no-answer/reorder; right = SIT tones. Answered calls are silent off-hook unless you patch audio into Audio In 1 or a matching USB answer clip is available. SIT plays once, then the line holds silence off-hook; busy and no-answer hang up after their timeouts and stay silently on-hook while the lever remains Up. Silence is normal until you lower the lever or start a fresh call. |
| **Changing Main on LINE restarts the call** | Intentional: Main selects the call outcome; changing it restarts from dial tone after ~200 ms so you can audition outcomes. |
| **After busy/no-answer the line goes quiet while lever stays Up** | Expected: the call auto-hung-up. Lower to Middle and raise Up again, or turn Main to another outcome, to start a fresh call. |
| **No sound on Audio Out 1 from `h`, coins or clicks** | 2600 Hz, guard and coin bursts live on **Audio Out 2**. `g` only sounds underneath a 2600 Hz burst (`h`). |
| **Loud white noise / hiss** | Unpatched inputs are gated by `Connected()` and zeroed in firmware. Audio In 1 is only heard when a LINE answer succeeds; Audio In 2 is only a very quiet LINE background texture scaled by Y. Idle DIAL is silent; Y max is a quiet old-line bed. |
| **Voice on Audio In 1 is silent** | Expected until the call outcome reaches **ANSWERED** (answer outcome + ringback completed). It is muted during dial tone, dialling, ringback, failures, flash and on DIAL. With Audio In 1 unpatched, a USB answer clip (if any) takes its place on answer. |
| **Keyboard not detected (LED 5 dark)** | The card is a USB host-only: plug the keyboard into the Workshop Computer's USB socket, use a Rev 1.1+ board. A keyboard and a USB computer cannot share the port simultaneously. |
| **`Space` does nothing / hold behaves differently** | `Space` tap is a 100 ms hook flash only while off-hook on LINE. On DIAL, hold Space ≥300 ms to toggle arm/disarm. On LINE the lever is the hook. |
| **`t` doesn't seem to change EU/US on panel** | EU/US pulse standard is keyboard-only now; default is EU 33/67. Press `t` with a keyboard to toggle. |
| **`Esc` hung up on LINE but the lever is still Up** | Esc latches on-hook while lever stays Up. Lower to Middle and raise Up, or turn Main to a new outcome, to call again. |

---

## Glossary

- **Break / make:** the two parts of a rotary pulse. The loop is broken for the
  break portion, then made again. Pulse Out 1 is active-high during each break.
- **pps:** pulses per second. Rotary rate is 6–12 pps on DIAL X.
- **DTMF:** Dual-Tone Multi-Frequency; ordinary phone keypad pairs per key.
- **MF:** Multi-Frequency; six blue-box signalling frequencies, always paired.
- **KP1 / KP2:** "Key Pulse" start signals (1100+1700 national, 1300+1700
  international). **ST** is end-of-digits (1500+1700). Keyboard-only on panel.
- **SIT:** Special Information Tones; three rising notes before "not in
  service". NA: 913.8/985.2, 1370.6/1428.5, 1776.7 Hz. ITU: 950/1400/1800 Hz.
- **Hook flash:** brief on-hook pulse while off-hook; keyboard `Space` tap does
  100 ms. The lever itself is the hook.
- **Outcome:** LINE result selected by Main: answer, busy, reorder,
  SIT-no-circuit, SIT-vacant, no-answer.
- **Last-10-dialled memory:** rolling array of the newest 10 DIAL digits with
  their protocols, pulse rates and EU/US standards; LINE uses it once full.
- **Answer clip:** a root-folder WAV from the USB stick played once on an
  answered LINE call when Audio In 1 is unpatched.
- **Patience:** ring cycles a no-answer call waits before hanging up.
- **Line character (Y):** shared macro adding telephone bandwidth narrowing,
  quiet 50 Hz hum, slow drift, faint hiss and slightly louder clicks.
- **Guard tone:** 3500 Hz tone at −12 dB under 2600 Hz bursts, keyboard `g`.
- **Trunk:** long-distance line between exchanges; the card's name and the
  2600 Hz "whistle-off" refer to this world.

---

## Synthesis notes

- 1024-entry int16 sine table (2 KiB), linear interpolation, 32-bit fixed-point
  phase accumulators. Per-sample DSP is integer; float only builds tables at
  startup. Frequency-to-phase conversion uses a Q24 fixed-point multiply, not a
  runtime 64-bit division, so tone starts stay well inside the 20 us budget.
- 401-entry pitch-factor table for ±200 cents (1-cent resolution).
- Clicks: noise burst ~2 ms one-pole decay per break/click plus 80 Hz thump for
  dial return; click level 500–1000 across Y.
- Line character: one-pole HP (~120→300 Hz) / LP (~10 kHz→3.4 kHz), quiet 50 Hz
  hum (max ~24 counts), ±2 % slow drift, faint band-limited hiss. Audio In 2
  is a subtle LINE background texture: max gain ~0.021 at Y=4095, zero at Y=0,
  band-limited by the Y filters and faded on/off; muted on DIAL/on-hook.
- Audio In 1 is gated to LINE `ANSWERED` only (with a ~1 ms fade), muted during
  dial tone, dialling, ringback, busy, reorder, SIT, silence, flash and DIAL.
- USB answer clips reuse the 538 Bootleg Radio streaming design: core 0 reads
  16-bit PCM WAV chunks into a 32 KB ring buffer, and core 1 resamples with a
  16.16 fixed-point rate step and linear interpolation, then scales to the
  engine's 12-bit range and feeds the same Y line-character/handset path.
- Audio In 1/2 are gated by `Connected()` in the engine and pre-zeroed in the
  firmware adapter; unpatched jacks cannot inject noise.
- Soft limiter table keeps summed outputs inside ±2046.
- Pulse jitter: 32-bit xorshift LFSR from a fixed seed (identical pattern every
  boot), ±1 % at 6 pps to ±5 % at 12 pps.
- Musical instrument, not a certified signalling encoder.

## Explicitly not implemented yet

- Web console / USB device SysEx stack (Route B) — v1 is host-only USB.
- Ring-modulation of the handset.
- Additional country progress-tone sets beyond NL and NA/ITU SIT.
- Subfolder WAV banks, compressed/8-bit WAV files, and simultaneous keyboard +
  sample-stick operation over a USB hub.
- DTMF decoding, PSTN/line interface, polyphony.

## Licence

MIT. `ComputerCard.h` is © Chris Johnson. TinyUSB host configuration adapted
from the ComputerCard `hid_keyboard_mouse` example and Dot Dash.

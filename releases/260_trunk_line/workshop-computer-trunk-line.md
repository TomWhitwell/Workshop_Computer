# TRUNK LINE — a telephone / phone-phreak card for the Workshop Computer

<!-- project: path:/home/pjoe/.openclaw/workspace -->

**Research date:** 2026-12-14
**Owner:** Joep Vermaat
**Target:** Music Thing Modular Workshop Computer, RP2040, C++/Pico SDK
**Status:** research brief only. No scope approved, no implementation started.

---

## 1. Verdict

Feasible, and unusually cheap to build in DSP terms — this is the opposite of the DUB Garden
problem. Everything here is a handful of sine oscillators, a click generator and a state
machine. No effect buffers, no float-heavy engine, no external library. Two or three oscillators
plus a lookup table is a rounding error against the RP2040's 48 kHz / ~20 µs sample budget.

The interesting part is not the tone synthesis, it is the **coupling**: one gesture — dialling a
digit — should produce a rhythm (the rotary break pulses), a tone (the signalling pair) and a
voltage (the digit itself) at the same instant. That is what makes it an instrument rather than a
tone generator with a menu.

A bounded search of the Workshop Computer catalogue at the pinned revision found **no
telephone/dialler card**. Closest neighbours, all useful as reference rather than duplication:

| Card | Why it is close | Why it is not this |
|---|---|---|
| `505_dot_dash` (Dot Dash) | USB keyboard in → beep + gate + pitch; typed text becomes rhythm and melody | Morse timing, not telephone signalling; no tone-pair table, no line states |
| `78_Talker` | LPC speech, deliberately broken into pitched/noise exciter components | Voice, not signalling; no dialler |
| `16_the_bells` | Permutation-pattern sequencer with pulses + v/oct | Rhythm only, no telephony |
| `404_BlackBox` | Self-generating patch in a box; good precedent for "every knob does something, it plays on its own" | Generic generative system |
| `538_bootleg_radio` | Nostalgia-object card with a strong identity | Sample playback from USB |

Outside the Workshop ecosystem the same idea exists in fragments — a DIY Eurorack rotary-dial
pulse generator (YouTube, 2020), a modem-sound drum module (Dial-Up, 2017), and a Mod Wiggler
DTMF "logic tone VCO" thread from the 2000s. None of them couple dial → pulses → tone pair →
line state in one card.

**One thing to state plainly, in the card's own README:** this is a musical instrument that
imitates the *sound* of a telephone network. It has no line interface and must never be patched
to a live PSTN line. Blue boxing was fraud, and the tones only ever worked because of in-band
signalling that no longer exists. Nothing here needs a telephone connection to be musical.

---

## 2. The source material, verified

### 2.1 Rotary (pulse / loop-disconnect) dialling

- Digits are sent as **breaks in the loop current**: 1 pulse = 1, … 9 pulses = 9,
  **0 = 10 pulses**.
- Nominal rate **10 pulses per second**; make/break ratio **33/67 in Europe, 39/61 in the US**.
  The UK Post Office standard is quoted as **66.6 ms break / 33.3 ms make**.
- **Inter-digit pause ≈ 800 ms.**
- Exceptions worth knowing: New Zealand counts 0 as ten and 1 as nine; Sweden counts 0 as one.
  Japan also used 20 pps.
- The mechanical character is not the pulses themselves but the **clatter**: the pulse wheel, the
  governor whine during wind-back, and the uneven spacing as a human hand lets the dial return.

Sources: 3amsystems World Tone Database, "Pulse dialing"; explorehall.com rotary-phone explainer;
NjerOeter/rotary-dial-pulse-tester (practical figures).

### 2.2 Tone dialling (DTMF)

Row (low) group **697, 770, 852, 941 Hz**; column (high) group **1209, 1336, 1477, 1633 Hz**.
Each key is one from each group. The fourth column (1633 Hz → A, B, C, D) was military/AUTOVON
and is the musically interesting one, because it is never heard on a normal keypad.

The pairs are deliberately **inharmonic**: 697/1209 is ≈ 12:7, 770/1336 ≈ 12:7, 941/1477 ≈ 11:7,
852/1477 ≈ 12:7, 770/1209 ≈ 11:7. They beat rather than blend, which is exactly why they read as
"machine" to the ear and why they are good raw oscillator material.

### 2.3 MF signalling — the blue box tones

Six frequencies, always in pairs: **700, 900, 1100, 1300, 1500, 1700 Hz**.

| Signal | Pair |
|---|---|
| KP1 (start, national) | 1100 + 1700 |
| KP2 (start, international) | 1300 + 1700 |
| 1 | 700 + 900 |
| 2 | 700 + 1100 |
| 3 | 900 + 1100 |
| 4 | 700 + 1300 |
| 5 | 900 + 1300 |
| 6 | 1100 + 1300 |
| 7 | 700 + 1500 |
| 8 | 900 + 1500 |
| 9 | 1100 + 1500 |
| 0 | 1300 + 1500 |
| ST (end of digits) | 1500 + 1700 |

Plus, from the same period archive:

- **2600 Hz** — the idle/disconnect tone on an in-band trunk. A ~1 s burst "whistles off" the
  trunk; the distant office then expects MF digits within roughly ten seconds.
- **Guard tone ≈ 3400–3600 Hz**, added under the 2600 Hz so a local single-frequency disconnect
  unit would not trip, because the higher tone attenuated away over the long-haul path before it
  reached the far end.
- **Red box coin tones: 1700 + 2200 Hz.** Timings disagree between sources — 60 ms vs 66 ms per
  nickel, dime as two tones with a gap, quarter as five shorter bursts. Treat the rhythm as
  folklore-flavoured, not specification.

Sources: textfiles.com `phreak/BOXES/misp67.phk` (MF table, 2600 Hz, guard tone mechanics);
Wikipedia "Blue box"; textfiles `phreak/BOXES/red.txt` and tech-faq (coin timings — conflicting).

### 2.4 Line states and call-progress tones

Netherlands (verified on 3amsystems for dial/busy/congestion):

| Tone | Frequency | Cadence |
|---|---|---|
| Dial tone | 425 Hz | continuous |
| Busy | 425 Hz | 0.5 on / 0.5 off |
| Congestion | 425 Hz | 0.25 on / 0.25 off |
| Ringing | 425 Hz | ≈ 1 on / 1 off *(secondary sources only — verify before shipping)* |

**Special Information Tones (SIT)** — the three rising notes before "the number you have dialled
is not in service". North American set: first segment 913.8 or 985.2 Hz, second 1370.6 or
1428.5 Hz, third always **1776.7 Hz**, durations 274 or 380 ms per segment. ITU version:
**950 / 1400 / 1800 Hz**, 330 ms each, repeating after about 1 s of silence.

The SIT family is the single most recognisable and least-used sound in this whole vocabulary, and
it is a ready-made three-note melodic motif with coded variations. That is a gift for a sequencer.

---

## 3. Platform facts (verified at the pinned ComputerCard revision)

Checked against `Demonstrations+HelloWorlds/PicoSDK/ComputerCard/ComputerCard.h` at commit
`f1ffcb54b0f5871963e822aa3670df98be72cf7d` (ComputerCard 0.4.0, MIT):

- `Knob{Main,X,Y}` → `KnobVal()` 0…4095, smoothed, may jitter.
- `Switch{Down,Middle,Up}`, `SwitchVal()`, `SwitchChanged()`; Down is momentary.
- `AudioIn1/2()` signed 12-bit, DC-coupled (96 kHz ADC averaged to 48 kHz).
- `AudioOut1/2()` signed −2048…2047, ≈ ±6 V. `CVOut*()` signed 12-bit; `CVOut*Precise()` 19-bit.
- `CVIn1/2()` signed 12-bit at 24 kHz, low-pass filtered — modulation only, not audio-rate.
- `PulseIn1/2()` with rising/falling-edge helpers; `PulseOut1/2(bool)` ≈ 0/5 V.
- Six PWM LEDs, `LedBrightness(0…5, 0…4095)`.
- `EnableNormalisationProbe()` + `Connected()/Disconnected()` for jack detection; probe can
  raise **fake edges on unplug** — confirm before acting on a pulse-triggered state change.
- `ProcessSample()` runs in interrupt context at 48 kHz, ≈ 20 µs budget: no allocation, no
  blocking, no flash writes, no unbounded loops.

Consequences for this card: tone pairs, clicks and the line state machine all fit comfortably.
The 12-bit output means the tone pair is not a laboratory signal generator — it will be roughly
72 dB SNR, which is plenty for a telephone aesthetic and honest about what it is.

---

## 4. Proposed card — "TRUNK LINE" (working name)

Alternatives if the name jars: **CENTRAL** (central office), **STEP** (step-by-step exchange),
**HOOK**, **KLOK**. Distinct from any existing card either way.

### 4.1 The core idea

**One dial gesture, three coupled outputs.** Everything else is built on that.

When a digit is "dialled":

1. A **pulse train** leaves Pulse Out 1 — N breaks, European 33/67 make/break, at the selected
   rate — and each break also makes an audible click.
2. A **tone pair** is gated on Audio Out 1 for the digit's duration.
3. A **CV** representing the digit appears on CV Out 1 and holds until the next digit.

Three different parts of the rack can act on the same event: a drum voice on the pulses, a
resonant filter or VCO on the tone pair, a sequencer or quantiser on the CV. That is the whole
argument for the card.

### 4.2 Three pages

| Switch | Page | Purpose |
|---|---|---|
| Up | **DIAL** | Manual dialling / dial as sequencer |
| Middle | **LINE** | Automatic call simulation: dial tone → digits → ringback → answer / busy / SIT |
| Down (momentary) | **PHREAK** | Direct tone access and burst generators |

Down stays momentary, so tapping it auditions the phreak material and releasing returns to the
previous page — same convention as Function Lab, and it keeps "hold" free for a mode toggle.

### 4.3 Controls

| Control | DIAL (Up) | LINE (Middle) | PHREAK (Down, while held) |
|---|---|---|---|
| **Main** | Digit to dial (1…0, then KP1, KP2, ST) | Call outcome: answer / busy / reorder / SIT-no-circuit / SIT-vacant / no-answer | Tone selection: 2600, 1750?, red-box coin, guard, KP/ST pair |
| **X** | Dial rate 6…12 pps (and thus click density) | Ringback cadence / patience before giving up | Burst length and repeat count |
| **Y** | Line character: click level, bandwidth/rolloff, hum | Line character (shared) | Guard-tone level under the 2600, and pitch offset |

- **Tap Down**: dial the selected digit (DIAL), or take the line off-hook / hang up (LINE).
- **Hold Down ≈ 600 ms**: toggle the dialling standard — **EU 33/67 ↔ US 39/61**, and with it
  the "1…9, 0 = 10" vs "0 first" counting quirk. One gesture, one meaningful switch.
- **Knob pickup** on every page change, as in Function Lab: a knob does not take over a stored
  value until it has passed through it. On boot, initialise the non-active pages to documented
  defaults.
- **No hidden double-click gestures.** One long press is the only compromise.

### 4.4 Jacks

| Jack | Function |
|---|---|
| **Pulse In 1** | Hook / gate. High = off-hook, low = on-hook. In LINE it starts and ends a call; in DIAL it arms the dialler. |
| **Pulse In 2** | Advance: each rising edge dials the next digit from a fixed memorable sequence (e.g. the SIT motif, or 0-1-1-4-4 for a certain country code). Makes the card a step sequencer clocked from the rack. |
| **Audio In 1** | The "handset": external audio enters the line. Passed dry when off-hook, band-limited to telephone bandwidth, and optionally ring-modulated by the tone pair. Card becomes a telephone-voice processor. |
| **Audio In 2** | Line noise / hum injection, or an audio-rate frequency-shift input for the tone pair. Documented as filtered and slow if used as CV. |
| **CV In 1** | Digit select, quantised to the 12-entry table — so a sequencer can dial. |
| **CV In 2** | Dial rate (positive = faster) or tone-pair pitch offset depending on page. |
| **Audio Out 1** | The line: tone pair, dial/busy/ringback/SIT, plus the handset signal. This is the "what a phone sounds like" output. |
| **Audio Out 2** | The exchange side, or the clicks alone: pulse-dial clatter, coin-tone bursts, 2600 Hz — the mechanical layer, kept separable so it can go to a different processor in the rack. |
| **CV Out 1** | Digit voltage, quantised to a scale-able 12-step table. The melody/sequence output. |
| **CV Out 2** | Line state as a voltage: on-hook / dial tone / dialling / ringing / answered / failed. Usable as an envelope or a page-select for other modules. |
| **Pulse Out 1** | Rotary break pulses — a clock with human-sounding jitter when X is high. |
| **Pulse Out 2** | Line events: off-hook, digit complete, answer, hang-up, SIT start. |

### 4.5 LEDs

Two columns of three, keeping the Function Lab convention but pointed at this card:

- Left (0, 2, 4): **line state** — 0 off-hook, 2 dialling/ringing, 4 failure or SIT.
- Right (1, 3, 5): **tone activity** — 1 pulse-train active, 3 tone pair gated, 5 external audio
  present at the handset input. This makes the card legible on a dark stage: you can see whether
  it is the dialler or the line that is making the sound.

---

## 5. Synthesis — deliberately simple, deliberately not hi-fi

- **Tone pair:** two phase-accumulator sine oscillators from a 1024-entry int16 table (2 KiB),
  linear interpolation, per-sample phase increment from a fixed frequency table. Fixed point,
  no float in the audio path.
- **Clicks:** a short noise burst with a one-pole decay, ~2–5 ms, plus a low thump for the dial
  return. Do **not** low-pass the click into politeness — the click is the sound.
- **Line character (knob Y):** one-pole high-pass around 300 Hz and low-pass around 3.4 kHz, plus
  a small amount of 50 Hz hum and a slowly drifting level, applied to the handset path. Cheap, and
  it is what actually sells the illusion.
- **State machine (LINE):** on-hook → dial tone (425 Hz continuous) → digits → ringback
  (1 s on / 1 s off) → outcome. Outcomes are chosen by Main: answer (line opens, handset audio
  passes), busy (0.5/0.5, then hang up), reorder (0.25/0.25), SIT variant (three rising tones then
  silence), or no-answer (ring forever). Every transition fires Pulse Out 2 and updates CV Out 2.
- **Accuracy claim:** frequencies are generated to within the table's precision and are correct
  for the *sound*. This is not a certified DTMF/MF encoder, and it does not claim ±1.5 % tolerance
  or twist. Say so in the README.

### Memory and CPU estimate

Two sine oscillators, one noise burst, four first-order filters, one state machine: well under
10 % of the sample budget at 144 MHz, a few KiB of tables. Flash and RAM are non-issues. The only
real-time rule to respect is keeping the state machine out of unbounded loops and never
allocating in `ProcessSample()`.

---

## 6. Musical patches this card should make possible (the acceptance test)

If these six do not work, the card is wrong:

1. **Dial as clock.** Pulse Out 1 → a percussion voice; dial 4-4-2-9 and the rhythm is the
   melody. Sweep X and the groove slows down like a hand letting go of the dial.
2. **Dial as pitch.** CV Out 1 → VCO; a sequence of digits becomes a melody in a fixed scale.
3. **Tone pair as material.** Audio Out 1 → a resonant filter with CV Out 2 on cutoff; the call
   progress states become an arrangement.
4. **Handset.** Voice or radio into Audio In 1, hook gate on Pulse In 1, and the card is a
   telephone-voice processor for a whole set — including the "line drops" as a compositional
   event.
5. **SIT motif.** Three rising tones as a recurring melodic signature, transposed by CV.
6. **2600 Hz as an instrument.** A gated 2600 Hz burst on Audio Out 2 into a spring reverb or a
   delay with long feedback — the "whistle off" as a percussive, tonal event.

---

## 7. Explicit non-goals for v1

- No PSTN/line interface, no transformer, no hook relay. Sound only.
- No preset memory, no USB, no sample playback.
- No attempt to be a certified signalling encoder. Frequency table accuracy is "correct to the
  ear and to a tuner", not to a standard.
- No DTMF **decoding** (listening to tones and turning them into digits). That is a much larger
  job and a different card.
- No multi-voice polyphony. Two tones at a time is the whole point.
- No exact reproduction of any specific exchange's cadences beyond the NL set and the NA/ITU SIT
  table; anything else is a documented approximation.

---

## 8. Staged plan

| Stage | Deliverable | Gate |
|---|---|---|
| 0 | This brief; UI and non-goals approved | Joep says yes to the panel map |
| 1 | Pure C++ engine, no hardware: tone table, phase accumulators, click generator, dialler pulse model, line state machine | Host tests: every frequency within 0.5 Hz of table; pulse count and make/break within one sample per 100 ms; no state machine hangs |
| 2 | Host render to WAV + FFT check; a script that renders the six acceptance patches | Spectra match; clicks audible; no clipping on summed outputs |
| 3 | Simulated panel: knob pickup, page changes, tap/hold, jack-unplug phantom edges | Automated gesture tests; no parameter jumps |
| 4 | Thin firmware adapter against ComputerCard; release build + memory report + UF2 | Builds; RAM/flash reported |
| 5 | Flash and play the six patches in the rack | Behaves in the rack, not just on the desk |

Report the rung reached, not the intention: researched → host-tested → firmware builds →
flashed → boots → behaves.

---

## 9. Open questions for Joep

1. **Name.** Trunk Line, Central, Step, Hook, Klok — or something with more dub in it.
2. **Weighting.** Should the card lean *sequencer* (dial → rhythm and pitch is the main event,
   tones are colour) or *sound object* (tones and line states are the main event, dialling is
   gesture)? The panel map above assumes sequencer-leaning, which is why CV Out 1 exists.
3. **Handset input.** Include the telephone-bandwidth voice path in v1, or leave Audio In 1 as a
   plain ring-mod input and defer the "your voice down a phone line" feature to v2?
4. **The Down page.** Is a third momentary page worth it, or should PHREAK material live on the
   LINE page's outcome list to keep the card to two pages?

---

## 10. Sources

- ComputerCard 0.4.0 API: `TomWhitwell/Workshop_Computer` @ `f1ffcb54b0f5871963e822aa3670df98be72cf7d`,
  `Demonstrations+HelloWorlds/PicoSDK/ComputerCard/ComputerCard.h` (MIT).
- Card catalogue check: same repo, `releases/` (154 entries) — no dialler/telephony card.
- Reference cards read: `505_dot_dash`, `78_Talker`, `16_the_bells`, `404_BlackBox`,
  `538_bootleg_radio`, `27_Siren`, `608_TelexIO` (READMEs).
- MF table, 2600 Hz, guard tone: `textfiles.com/phreak/BOXES/misp67.phk`.
- Red box coin tones: `textfiles.com/phreak/BOXES/red.txt`; tech-faq.com/red-box.html;
  Wikipedia "Red box (phreaking)" — timings conflict between sources.
- Blue box overview: Wikipedia "Blue box (phreaking)".
- Pulse dialling: 3amsystems World Tone Database "Pulse dialing"; explorehall.com rotary explainer;
  NjerOeter/rotary-dial-pulse-tester.
- DTMF: Wikipedia "DTMF signaling"; RF Cafe DTMF frequency table.
- SIT: dialupsounds.com/sit-tones (NA code table, ITU comparison); w4zt.com SIT frequencies.
- Netherlands tones: 3amsystems World Tone Database, Netherlands (dial, busy, congestion
  verified; ringing from secondary sources only).
- Outside-ecosystem prior art: "Eurorack DIY: Rotary dial module" (YouTube, 2020); Dial-Up modem
  drum module (Synthtopia, 2017); Mod Wiggler "DTMF Tone Generator Module" thread.

---

## 11. Addendum 2026-12-14 — input surfaces: USB keyboard vs. a web console

Joep's follow-up: the tone vocabulary is rich enough that three knobs can't reach it. Two
suggestions: a web service component, or a Dot Dash–style USB keyboard with letter keys setting
extra state. Both are the right diagnosis. The answer is constrained by the RP2040's USB
hardware, so it needs stating plainly before anything gets built.

### 11.1 The constraint, verified

The RP2040 has **one** USB controller, on one port. It can be a host or a device, not both at
once — and on this board the role is chosen from the CC pins at boot, not from a firmware switch.

- `ComputerCard::USBPowerState()` returns `DFP` / `UFP` / `Unsupported`
  (`ComputerCard.h`, pinned commit `f1ffcb54`, lines 74 and 336).
- Simple MIDI compiles **both** stacks and picks one at runtime:
  `#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_HOST | OPT_MODE_DEVICE)` in its `tusb_config.h`,
  then `SetDeviceHostMode()` does `isUSBMIDIHost = (USBPowerState() == DFP)` in
  `WebInterfaceComputerCard.h`. So "both stacks in one binary" is proven and shipped.
- Dot Dash does the opposite: host only (`CFG_TUH_ENABLED 1`, no device stack), with
  `tusb_init(BOARD_TUH_RHPORT, host_init)` on core 0 and the audio engine on core 1.

**Consequences:**

1. A browser "web console" is a **USB device** connection. You cannot have the keyboard and the
   computer plugged in at the same time. They are alternative modes of the same socket.
2. There is **no network hardware** on the Workshop Computer. "Web service" can only mean a
   browser page tethered by USB — never a WiFi/HTTP service. Worth killing early; a genuinely
   networked console would need a Pi or an ESP32 in the rack.
3. Keyboard-as-host needs a **Rev 1.1 or later** board (per the 538 card's README, which needs the
   same thing). Dot Dash already works this way on Joep's unit, so this is satisfied — but the
   card's own README should repeat the requirement.

### 11.2 Recommendation: keyboard first, console second, neither required

Ranked by cost, and by what still works on a stage with no laptop:

| Route | Effort | Works standalone | Notes |
|---|---|---|---|
| **A. USB keyboard, mnemonic keymap** | low | yes | Reuses Joep's own Dot Dash HID host, `tusb_config.h`, core split and lock-free queue. MIT, his copyright — no licensing question at all. |
| **B. Web console over USB MIDI/SysEx** | medium | no | Add the device stack alongside the host stack, select by `USBPowerState()`, SysEx protocol modelled on `06_usb_audio`. |
| **C. Networked console (Pi/ESP32)** | high | no | Different project. The Cardputer he already owns could be the console — one line, not a plan. |

**Non-negotiable rule for both: the card must be fully playable with nothing plugged in.** Knobs,
switch and jacks alone must reach every sound. Dot Dash sets the precedent (it loops `SOS` with no
keyboard); here the unplugged state should be a slow automatic exchange — dial tone, a number, a
ring, an answer — so the card is alive and legible on power-up. USB is an enhancement, never a
dependency, and never a reason a patch can't be reproduced.

### 11.3 Route A — the phone's own keypad as the layout

The keymap should not be arbitrary. It should follow the object being imitated, so that muscle
memory from a real phone does the work. The trick that unlocks the whole vocabulary: **the same
digit key means the same number in three signalling worlds, selected by modifier.**

| Modifier | Protocol | Why |
|---|---|---|
| none | **DTMF** tone pair | what a phone actually does |
| **Shift** | **MF** pair | the blue-box world |
| **Ctrl** | **rotary pulse train** | the mechanical world |

So `7` is DTMF 7, `Shift+7` is MF 7, `Ctrl+7` is seven break-pulses. One key, three sounds, one
idea. That single mapping is the card's thesis and it makes the "wealth of choices" teachable
instead of memorised.

Letters are free (they are not digits), so the phreak material sits on mnemonics:

| Key | Action |
|---|---|
| `0`–`9`, `*`, `#` | digit in the protocol layer chosen by modifier |
| `a`–`d` (Shift) | DTMF fourth column — the military A/B/C/D pairs nobody ever hears |
| `k` / `Shift+k` | KP1 / KP2 — **K**ey pulse |
| `s` | ST, end of digits — **S**Tart |
| `Space` | hook switch: tap = flash, hold = on/off hook |
| `Enter` | send ST and place the call |
| `Backspace` | delete last digit |
| `Esc` | hang up, clear |
| `h` (hold) | 2600 Hz burst — the whistle-off |
| `g` | guard tone on/off under the 2600 |
| `n` / `d` / `q` | red box nickel / dime / quarter |
| `t` | cycle country tone set (NL / US / UK / …) |
| `f` | cycle the line outcome that `Enter` will land on |
| `p` then a digit | store the dialled number into slot 0–9 |
| `F1`–`F8` | the eight North American SIT codes |
| `F9` | ITU SIT (950/1400/1800) |

Saving a dialled number as a "phone number" is both the flash-storage use case and a genuinely
musical one: the numbers you like become presets you dial back later.

**LED readout** (six LEDs, one meaning each, since there is no screen):

- LED 0 / 1 / 2 — current protocol: DTMF / MF / pulse. Exactly one lit.
- LED 3 — off-hook.
- LED 4 — blinks on a flash write, then holds for a second on success.
- LED 5 — keyboard connected (same convention as Dot Dash).

### 11.4 Storage

Proven pattern, copied from `06_usb_audio/src/main.cpp`:

```c
multicore_lockout_start_blocking();
uint32_t ints = save_and_disable_interrupts();
flash_range_erase(FLASH_TARGET_OFFSET, 4096);
flash_range_program(FLASH_TARGET_OFFSET, buf, len);
restore_interrupts(ints);
multicore_lockout_end_blocking();
```

with `FLASH_TARGET_OFFSET = PICO_FLASH_SIZE_BYTES - 4096`. Ten slots of a few dozen bytes is
nothing. Two conditions: the audio engine must be `copy_to_ram` (Dot Dash already does this, and
it also removes flash-cache jitter from the audio path), and writes happen only on an explicit
`p` gesture — never per note, or the flash wears out and the audio glitches on every keypress.

A version byte at offset 0, as in the USB audio card, so a firmware change can invalidate stale
slots instead of loading garbage.

### 11.5 Route B — the console, if it is still wanted afterwards

Same firmware, second branch. At boot, `USBPowerState() == DFP` → host/keyboard path;
`UFP` → device path with the MIDI device stack up and a SysEx handler. Protocol modelled on the
USB audio card's `F0 7D <cmd> … F7`:

- cmd 1 — dial / note / tone request
- cmd 2 — write a named program to a slot
- cmd 3 — read back current line state and buffer (so the page can *display* the exchange)
- cmd 4 — load a slot

What the console genuinely buys: named presets instead of mnemonics, a visual 12-key pad, a
searchable tone library, and a live readout of the line state. What it costs: a laptop, a working
Web MIDI browser (Chromium and Firefox 108+; Safari is still unsupported per caniuse), and the
keyboard is unavailable while it's plugged in.

Two honest footnotes: `0x7D` is the **non-commercial** MIDI SysEx ID — fine for a hobby card, a
caveat if it is ever sold; and the audio is still made by the card, so the browser is a controller,
never the instrument.

### 11.6 What this changes in the v1 scope

Nothing in §4. The panel map, jacks and state machine stand. Route A adds a fourth input surface
and a tiny flash store; it does not add a control, a jack or a synthesis technique. It is the
correct answer to "there are too many tones for three knobs" — because a keyboard is a 60-key
instrument and the phone keypad is already a familiar layout.

Open question for Joep stands from §9, plus one new one: **is the unplugged automatic exchange the
right default behaviour, or should it default to a plain 425 Hz dial tone waiting for a key?**

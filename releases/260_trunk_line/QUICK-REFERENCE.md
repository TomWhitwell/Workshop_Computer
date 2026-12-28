# TRUNK LINE — Quick Reference

> **Sound-only instrument.** No line interface. Never patch to a live PSTN
> telephone line. Full guide: [README.md](README.md).

## The phone model

| Switch | Page / action |
|---|---|
| **Middle (rest)** | **DIAL**: choose digit/style, then tap Down to dial |
| **Up** | **LINE**: lever is the hook — dial tone, then last-10-dialled memory (or 867-5309), then outcome; lower to Middle to hang up and return to DIAL |
| **Down** (momentary) | On DIAL only: dial selected digit. Ignored when crossing down from LINE |

Knobs are **absolute** — no pickup. No idle auto-call. No long-press gestures.

## Knobs

| Knob | DIAL (switch Middle) | LINE (switch Up) |
|---|---|---|
| **Main** | Digit **1–9, 0** (10 zones) | Outcome: **centre 40–60 % = answer**; left: busy 0–20 %, no-answer 20–30 %, reorder 30–40 %; right: SIT-no-circuit 60–80 %, SIT-vacant 80–100 %. Changing restarts call after ~200 ms |
| **X** | Protocol/rate: 0–20 % DTMF, 20–40 % MF, 40–100 % pulse (6–12 pps) | Ringback cadence/patience: low 1/1 s, 2 rings; centre ~1.5/1.5 s, 4 rings; high 2/2 s, 8 rings. Answer opens after 3 cycles |
| **Y** | Line character: clean/wide → narrow 300–3400 Hz, quiet 50 Hz hum, ±2 % drift, faint hiss, slightly louder clicks | Same shared line character |

## Jacks

| Jack | Function |
|---|---|
| **Audio Out 1** | Full line: DTMF/MF pairs, 425 Hz progress tones, SIT, handset / USB answer clip, quiet hum/hiss, clicks |
| **Audio Out 2** | Mechanical/phreak bus: rotary clicks + thump, coin bursts, 2600 Hz + guard |
| **CV Out 1** | Chromatic 1 V/oct: 1=C4 (60) … 0=A4 (69), KP1=A♯4 (70), KP2=B4 (71), ST=C5 (72), A–D=73–76 |
| **CV Out 2** | LINE: 0 V on-hook, 1 V dial tone, 2 V dialling, 3 V ringing, 4 V answered, 5 V failed. DIAL: 2 V during gesture, 0 V idle |
| **Pulse Out 1** | Active-high break pulses: N per digit (0 = 10), EU/US ratio, deterministic jitter |
| **Pulse Out 2** | ~2 ms trigger: off-hook, digit complete, flash, answer, hang-up, SIT start |
| **CV In 1** | DIAL: digit select, 10 zones over 0…+5 V (1–9, 0). LINE: ignored |
| **CV In 2** | DIAL pulse band: rate ±3 pps. LINE: all generated tone pitch ±200 cents |
| **Pulse In 1** | Patched high = armed/off-hook, low = disarmed/on-hook; unpatched DIAL armed, LINE follows lever |
| **Pulse In 2** | DIAL: rising edge dials selected digit; LINE: ignored |
| **Audio In 1** | Answering-line audio: muted through dial tone/dialling/ringback/failures/flash and on DIAL; opens only when a LINE answer outcome reaches ANSWERED. Filtered by Y. If unpatched, a USB stick answer clip plays instead |
| **Audio In 2** | Subtle LINE-only background texture when Connected()/off-hook; heavily attenuated, scaled by Y (Y=0 = clean), muted on DIAL/on-hook |

## LEDs (grid 0 1 / 2 3 / 4 5)

| LED | Meaning |
|---|---|
| **0** (left) | DTMF protocol |
| **2** (left) | MF protocol |
| **4** (left) | Pulse protocol |
| **1** (right) | **DIAL mode** active (slow blink if patched Pulse In 1 disarms it) |
| **3** (right) | **LINE mode** active: solid on-hook/answered/dialling; slow blink dial tone/ringing; fast blink failure/SIT |
| **5** (right) | USB keyboard connected |

Exactly one left LED = protocol; exactly one right mode LED = DIAL/LINE.

## Keyboard (optional USB host)

| Keys | Action |
|---|---|
| `0`–`9` | DTMF pair (+ CV), appends to 16-digit buffer |
| `Shift` + `0`–`9` | MF pair (+ CV) |
| `Ctrl` + `0`–`9` | Rotary pulse train (+ CV) |
| `Shift` + `a`–`d` | DTMF A/B/C/D (1633 Hz) |
| `k` / `Shift`+`k` | MF KP1 / KP2 |
| `s` | MF ST |
| `Enter` | DIAL: dial buffer, then MF ST (ST alone if empty). LINE: place call — buffer (recorded protocol) or last-10/default number if empty — with the selected outcome |
| `Backspace` / `Esc` | Delete last digit / clear buffer, hang up, cancel SIT loop |
| `Space` tap / hold | Tap (<300 ms) = 100 ms hook flash off-hook; hold (≥300 ms) = toggle DIAL arm/disarm (no-op while Pulse In 1 is patched) |
| `h` | 1.0 s 2600 Hz burst on Audio Out 2 |
| `g` | Toggle 3500 Hz guard at −12 dB under 2600 bursts |
| `n` / `d` / `q` | Red-box nickel / dime / quarter on Audio Out 2 |
| `f` | Cycle LINE outcome (same debounce restart as Main) |
| `t` | Toggle EU/US pulse standard (default EU) |
| `F1`–`F8` | North American SIT codes (see README table) |
| `F9` | ITU SIT loop (950/1400/1800 Hz, 330 ms each + ~1 s gap) until another key/Esc |

Plain digit = DTMF, Shift = MF, Ctrl = pulse regardless of panel X band. KP/ST
always MF. Plain `d` = coin dime; `Shift+d` = DTMF D. The typed 16-digit buffer
is keyboard-only (panel taps / Pulse In 2 dial without changing it), persists
after `Enter` and hang-up, and is cleared by `Backspace` / `Esc`. No flash slots.

## USB sample stick (optional, replaces keyboard on the shared socket)

- FAT32/exFAT stick; **uncompressed 16-bit PCM WAV** (mono/stereo, 1–192 kHz) in
  the **root only** (no subfolders), up to 32 files.
- `0.wav`–`9.wav` select by the called number's **last digit**; otherwise random
  from all root WAVs (no immediate repeat). Default 867-5309 matches `9.wav`.
- Plays once on LINE **ANSWERED** only when **Audio In 1 is unpatched**; through
  Y line character; stops on hang-up / outcome restart / Audio In 1 patched;
  muted during hook flash. Keyboard and stick cannot be used together (no hub).

## LINE call facts

- Up starts: 1 s 425 Hz dial tone → stored last-10 dialled digits with recorded
  protocols (DTMF/MF/pulse, plus pulse rate/EU-US standard), or 867-5309 in DTMF
  until 10 DIAL digits collected → outcome. Every DIAL digit (panel Down,
  Pulse In 2, keyboard digit) feeds the rolling 10-slot memory.
- **answer**: 3 ring cycles (X cadence is always 1–2 s on/off, never busy-fast)
  → answer click → handset (Audio In 1) or USB answer clip if Audio In 1
  unpatched, until hang-up.
- **no-answer**: ringback until patience expires → auto hang-up.
- **busy**: 425 Hz 0.5/0.5 s, auto hang-up after ~10 s.
- **reorder**: 425 Hz 0.25/0.25 s until hang-up.
- **SIT-no-circuit / SIT-vacant**: three SIT tones, then silence off-hook.
- After busy/no-answer timeout while lever remains Up: stays on-hook; lower/raise
  lever or change Main to call again.
- Lower lever to Middle = hang up + return to DIAL. No idle auto-demo.

## Tone families

- **DTMF:** rows 697/770/852/941 Hz × columns 1209/1336/1477/1633 Hz.
- **MF:** 700/900/1100/1300/1500/1700 Hz pairs; KP1 1100+1700, KP2 1300+1700,
  ST 1500+1700.
- **NL progress:** 425 Hz; dial continuous, busy 0.5/0.5 s, reorder 0.25/0.25 s.
- **SIT:** NA third tone always 1776.7 Hz; F1–F8 combinations of 913.8/985.2,
  1370.6/1428.5, 274/380 ms. ITU 950/1400/1800 Hz.
- **2600 Hz / guard:** 2600 Hz; guard 3500 Hz at −12 dB.
- **Red box coins:** 1700 + 2200 Hz.

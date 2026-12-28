# Scierie

**A four-voice polyphonic synthesizer card for the Music Thing Modular Workshop System Computer.**

Scierie is an alternative firmware for the Music Thing Modular Workshop System Computer (Rev 1.1).

It turns the Computer card into a MIDI-controlled synthesizer with up to four voices and two Saw Wave oscillators per voice based on MI Braids.

[![Watch the Scierie demo](https://img.youtube.com/vi/4sPQpiW_2Kc/hqdefault.jpg)](https://youtu.be/4sPQpiW_2Kc)

## Features

- Four-voice polyphony.
- Two Saw Wave oscillators (Braids) per voice with detune parameter for the second oscillator (eight oscillators in total).
- Mono and Poly modes.
- Portamento in Mono Mode.
- USB MIDI Host input.
- MIDI Note On / Note Off and velocity response.
- MIDI Pitch Bend, with a range of ±1 octave.
- MIDI Mod Wheel (CC1) mapped to Timbre (Osc2 tuning).
- MIDI Channel Aftertouch converted to CV OUT 2.
- ADSR envelope.
- CV IN 1 modulation of Timbre with attenuation control.
- CV IN 2 pitch modulation with attenuation control.
- MIDI note-to-CV conversion on CV OUT 1 (1V/oct).

## MIDI

Scierie receives MIDI through the Computer card's USB Host connection. It can power the USB keyboard (tested with Arturia Keystep and Torso T1).

Supported MIDI messages include Note On / Note Off, Velocity, Pitch Bend, Mod Wheel (CC1), and Channel Aftertouch.

## CV inputs and outputs

### CV inputs

- **CV IN 1:** controls Timbre modulation (Osc2 Tuning, ±1 octave).
- **CV IN 2:** controls pitch modulation (±1 octave).

Both inputs have independent attenuation controls. CV IN 2 modulation is combined with MIDI Pitch Bend.

### CV outputs

- **CV OUT 1:** MIDI note pitch, calibrated to 1V/oct. C3 = 0V, C4 = +1V, C2 = -1V.
- **CV OUT 2:** MIDI Channel Aftertouch converted to 0–5V.

## Controls

The Z switch selects between three control banks:

- **Z Middle:** Main controls Timbre, X controls portamento in Mono Mode and Y controls Pitch of both oscillators.
- **Z Up:** ADSR controls. Main controls Decay/Release Time, X controls Attack Time, Y controls Sustain Level.
- **Z Down:** Switches between Mono and Poly Mode. If Z is held down: Main controls CV input 1 attenuation, Y controls CV input 2 attenuation.

The firmware remembers the values of the different control banks and uses pickup behaviour when switching between them.

## Hardware

- Music Thing Modular Workshop System Computer
- Hardware revision: Rev 1.1

## Installation

Download `Scierie.uf2` from this release folder. Connect the Computer card to your computer in bootloader mode and copy the `.uf2` file to the mounted drive.

## Source code and licence

The complete source code and build files are available at [github.com/ikkini1/Scierie](https://github.com/ikkini1/Scierie).

Scierie is released under the MIT License. Third-party components retain their original copyright notices and licence terms; see the [source repository](https://github.com/ikkini1/Scierie) for the full notices.

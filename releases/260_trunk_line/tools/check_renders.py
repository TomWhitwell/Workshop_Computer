#!/usr/bin/env python3
"""Check the six rendered acceptance WAVs for expected spectral content.

Pure standard library (wave + Goertzel), no numpy needed.
Run from the release directory after build/render_patches has generated renders/.
"""
import math
import os
import struct
import sys
import wave


def read_wav(path):
    with wave.open(path, "rb") as w:
        assert w.getnchannels() == 2 and w.getsampwidth() == 2 and w.getframerate() == 48000, path
        n = w.getnframes()
        raw = w.readframes(n)
    vals = struct.unpack("<" + "h" * (n * 2), raw)
    left = vals[0::2]
    right = vals[1::2]
    return left, right


def goertzel_power(samples, start, length, freq, sr=48000):
    start = max(0, start)
    end = min(len(samples), start + length)
    n = end - start
    if n <= 0:
        return 0.0
    w = 2.0 * math.pi * freq / sr
    coeff = 2.0 * math.cos(w)
    s1 = s2 = 0.0
    for i in range(start, end):
        s0 = samples[i] + coeff * s1 - s2
        s2 = s1
        s1 = s0
    return (s1 * s1 + s2 * s2 - coeff * s1 * s2) / (n * n)


def rms(samples, start=0, end=None):
    if end is None:
        end = len(samples)
    start = max(0, start)
    end = min(len(samples), end)
    if end <= start:
        return 0.0
    return math.sqrt(sum(float(v) * v for v in samples[start:end]) / (end - start))


def check(cond, msg):
    if not cond:
        print("FAIL:", msg)
        return 1
    return 0


def main():
    failures = 0
    files = [
        "renders/01_dial_as_clock.wav",
        "renders/02_dial_as_pitch.wav",
        "renders/03_line_states.wav",
        "renders/04_handset.wav",
        "renders/05_sit_motif.wav",
        "renders/06_2600_echo.wav",
    ]
    for f in files:
        if not os.path.exists(f):
            print("FAIL: missing", f)
            return 1
        l, r = read_wav(f)
        peak = max(max(abs(v) for v in l), max(abs(v) for v in r))
        failures += check(peak <= 2047, f"{f}: peak {peak} > 2047")
        failures += check(rms(l) > 5 or rms(r) > 5, f"{f}: silent output")
        print(f"{f}: {len(l)/48000:.1f}s, peak={peak}, rmsL={rms(l):.1f}, rmsR={rms(r):.1f}")

    # 01: pulse-triggered percussion + click bus.
    l, r = read_wav(files[0])
    failures += check(rms(r) > 1.0, "01: no mechanical click audio on right")
    failures += check(rms(l) > 1.0, "01: no dial audio on left")

    # 02: VCO notes 4 (MIDI 63 ~311 Hz) and 9 (MIDI 68 ~415 Hz) are present.
    # Digits start at ~0, 45000, 90000, 135000 samples; gate is active for the
    # 80 ms digit duration right after each tap.
    l, r = read_wav(files[1])
    failures += check(goertzel_power(l, 700, 2800, 311.1) > 100.0, "02: missing digit 4 VCO pitch (~311 Hz)")
    failures += check(goertzel_power(l, 135800, 2800, 415.3) > 100.0, "02: missing digit 9 VCO pitch (~415 Hz)")

    # 03: 425 Hz dial/progress tone and DTMF tones present.
    l, r = read_wav(files[2])
    failures += check(goertzel_power(l, 12000, 16000, 425.0) > 1000.0, "03: missing 425 Hz dial tone")
    failures += check(goertzel_power(l, 49000, 2800, 852.0) > 100.0, "03: missing 852 Hz DTMF row tone")

    # 04: band-limited voice signal present on the line output.
    l, r = read_wav(files[3])
    failures += check(rms(l) > 20.0, "04: handset audio missing")
    failures += check(goertzel_power(l, 48000, 24000, 180.0) > 100.0, "04: voice fundamental missing")

    # 05: NA SIT first tone 913.8 and ITU 950/1400/1800 loop present.
    l, r = read_wav(files[4])
    failures += check(goertzel_power(l, 3000, 8000, 913.8) > 500.0, "05: missing 913.8 Hz SIT tone")
    failures += check(goertzel_power(l, 198000, 9000, 950.0) > 500.0, "05: missing 950 Hz ITU SIT tone")
    failures += check(goertzel_power(l, 235000, 9000, 1800.0) > 500.0, "05: missing 1800 Hz ITU SIT tone")

    # 06: 2600 Hz + 3500 Hz guard tone on Audio Out 2 / delayed right channel.
    l, r = read_wav(files[5])
    failures += check(goertzel_power(r, 24000, 32000, 2600.0) > 500.0, "06: missing 2600 Hz burst")
    failures += check(goertzel_power(r, 24000, 32000, 3500.0) > 100.0, "06: missing 3500 Hz guard tone")

    if failures:
        print(f"{failures} render checks failed")
        return 1
    print("all render checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())

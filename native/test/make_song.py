#!/usr/bin/env python3
"""Writes a small 8 channel song for the tests, without using any OpenMPT code.

Usage: make_song.py <song.mod> <cells.txt>
The second file lists what the pattern editor must show, one row per line.
"""
import math
import random
import struct
import sys

PERIODS = [856, 808, 762, 720, 678, 640, 604, 570, 538, 508, 480, 453,
           428, 404, 381, 360, 339, 320, 302, 285, 269, 254, 240, 226,
           214, 202, 190, 180, 170, 160, 151, 143, 135, 127, 120, 113]
NAMES = ["C-", "C#", "D-", "D#", "E-", "F-", "F#", "G-", "G#", "A-", "A#", "B-"]
CHANNELS, ROWS = 8, 64

random.seed(1)
samples = [
    ("square lead", bytes((40 if i % 32 < 12 else -40) & 0xFF for i in range(64)), True, 48),
    ("soft bass", bytes(int(90 * math.sin(2 * math.pi * i / 64)) & 0xFF for i in range(128)), True, 64),
    ("bright chord", bytes((i % 32 * 4 - 64) & 0xFF for i in range(64)), True, 32),
    ("kick", bytes(int(120 * (1 - i / 2000) * math.sin(300 / (1 + i / 150))) & 0xFF for i in range(2000)), False, 64),
    ("snare", bytes(int(random.uniform(-100, 100) * (1 - i / 2400)) & 0xFF for i in range(2400)), False, 56),
    ("hi-hat", bytes(int(random.uniform(-90, 90) * (1 - i / 500)) & 0xFF for i in range(500)), False, 30),
]

# note (0 = C of the lowest octave), sample, effect, parameter
empty = (None, 0, 0, 0)
patterns = []
chords = [[(9, "m"), (5, ""), (0, ""), (7, "")], [(2, "m"), (9, "m"), (4, ""), (4, "")]]
melodies = [[21, 24, 28, 26, 24, 23, 21, 19], [26, 24, 21, 24, 23, 20, 23, 28]]
for number in range(2):
    rows = [[empty] * CHANNELS for _ in range(ROWS)]
    for bar, (root, kind) in enumerate(chords[number]):
        start = bar * 16
        for beat in range(8):  # bass and arpeggio
            rows[start + beat * 2][1] = (root + (12 if beat % 4 == 3 else 0), 2, 0xC if beat % 2 else 0, 0x28 if beat % 2 else 0)
        rows[start][2] = (root + 12, 3, 0, 0x37 if kind == "m" else 0x47)
        for row in range(1, 16):
            rows[start + row][2] = (None, 0, 0, 0x37 if kind == "m" else 0x47)
        rows[start][3] = (root + 19, 3, 0x8, 0xC0)
        rows[start + 8][3] = (None, 0, 0xA, 0x02)
        rows[start][0] = (melodies[number][bar * 2], 1, 0, 0)
        rows[start + 6][0] = (melodies[number][bar * 2 + 1], 1, 0x3, 0x10)
        rows[start + 10][0] = (None, 0, 0x4, 0x46)
        for beat in range(4):  # drums
            rows[start + beat * 4][4] = (12, 4, 0, 0) if beat % 2 == 0 else empty
            rows[start + beat * 4][5] = (12, 5, 0, 0) if beat % 2 else empty
            rows[start + beat * 4 + 2][6] = (24, 6, 0xC, 0x18)
        rows[start + 14][7] = (12 + bar, 5, 0xE, 0x93)
    rows[0][7] = (None, 0, 0xF, 0x06 if number == 0 else 0x05)
    patterns.append(rows)

orders = [0, 1, 0, 1]
out = b"Linux test song".ljust(20, b"\0")
for i in range(31):
    if i < len(samples):
        name, data, loop, volume = samples[i]
        out += name.encode().ljust(22, b"\0") + struct.pack(">HBBHH", len(data) // 2, 0, volume, 0, len(data) // 2 if loop else 1)
    else:
        out += bytes(22) + struct.pack(">HBBHH", 0, 0, 0, 0, 1)
out += bytes([len(orders), 127]) + bytes(orders).ljust(128, b"\0") + b"8CHN"
for rows in patterns:
    for row in rows:
        for note, sample, effect, param in row:
            period = PERIODS[note] if note is not None else 0
            out += bytes([(sample & 0xF0) | (period >> 8), period & 0xFF, ((sample & 0x0F) << 4) | effect, param])
for _, data, _, _ in samples:
    out += data
with open(sys.argv[1], "wb") as f:
    f.write(out)

with open(sys.argv[2], "w") as f:
    for number, rows in enumerate(patterns):
        for index, row in enumerate(rows):
            cells = []
            for note, sample, effect, param in row:
                text = f"{NAMES[note % 12]}{note // 12 + 4}" if note is not None else "..."
                text += f"{sample:02d}" if sample else ".."
                text += f"{effect:X}{param:02X}" if effect or param else "..."
                cells.append(text)
            f.write(f"{number} {index} {' '.join(cells)}\n")

#!/usr/bin/env python3
"""Writes a MIDI file and a tiny SoundFont with a sine wave for all General MIDI programs.

Usage: make_midi.py <folder>
Creates test.mid and soundfonts/default.sf2 in the folder.
"""
import math
import os
import struct
import sys


def chunk(name, data):
    return name + struct.pack("<I", len(data)) + data + b"\0" * (len(data) % 2)


def form(name, *chunks):
    return chunk(b"LIST", name + b"".join(chunks))


def name(text):
    return text.encode().ljust(20, b"\0")


length, rate = 4410, 44100
wave = b"".join(struct.pack("<h", int(12000 * math.sin(2 * math.pi * i / 100))) for i in range(length)) + bytes(92)
presets = [(program, 0) for program in range(128)] + [(0, 128)]
phdr = b"".join(name(f"Sound {bank}-{program}") + struct.pack("<HHHIII", program, bank, i, 0, 0, 0) for i, (program, bank) in enumerate(presets))
phdr += name("EOP") + struct.pack("<HHHIII", 0, 0, len(presets), 0, 0, 0)
bags = b"".join(struct.pack("<HH", i, 0) for i in range(len(presets) + 1))
pgen = struct.pack("<HH", 41, 0) * len(presets) + bytes(4)  # Instrument
soundfont = b"sfbk" + form(b"INFO", chunk(b"ifil", struct.pack("<HH", 2, 1)), chunk(b"isng", b"EMU8000\0"), chunk(b"INAM", b"Test\0\0")) \
    + form(b"sdta", chunk(b"smpl", wave)) \
    + form(b"pdta", chunk(b"phdr", phdr), chunk(b"pbag", bags), chunk(b"pmod", bytes(10)), chunk(b"pgen", pgen),
           chunk(b"inst", name("Sine") + struct.pack("<H", 0) + name("EOI") + struct.pack("<H", 1)),
           chunk(b"ibag", struct.pack("<HHHH", 0, 0, 2, 0)), chunk(b"imod", bytes(10)),
           chunk(b"igen", struct.pack("<HBBHH", 43, 0, 127, 53, 0) + bytes(4)),  # Key range, sample
           chunk(b"shdr", name("Sine") + struct.pack("<IIIIIBbHH", 0, length, 1000, 4000, rate, 69, 0, 0, 1) + name("EOS") + bytes(26)))

track = b""
for channel, program, key in ((0, 0, 60), (1, 40, 67), (2, 73, 72), (9, 0, 36), (9, 0, 38)):
    if channel != 9:
        track += bytes((0, 0xC0 | channel, program))
    track += bytes((0, 0x90 | channel, key, 100, 96, 0x80 | channel, key, 0))
track += bytes((0, 0xFF, 0x2F, 0))

folder = sys.argv[1]
os.makedirs(folder + "/soundfonts", exist_ok=True)
with open(folder + "/soundfonts/default.sf2", "wb") as f:
    f.write(b"RIFF" + struct.pack("<I", len(soundfont)) + soundfont)
with open(folder + "/test.mid", "wb") as f:
    f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, 96) + b"MTrk" + struct.pack(">I", len(track)) + track)

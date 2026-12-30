#!/usr/bin/env python3
"""Checks the structure of a MIDI file and shows what each track contains, without using any OpenMPT code.

Usage: check_midi.py <file.mid> [<program of a melodic track> <percussion key>]
"""
import struct
import sys

data = open(sys.argv[1], "rb").read()
assert data[:4] == b"MThd"
size, kind, count, ppq = struct.unpack(">IHHH", data[4:14])
assert (size, kind) == (6, 1) and ppq, "header"
pos, tracks, programs, drums, lengths, notes = 14, 0, set(), set(), set(), 0
while pos < len(data):
    assert data[pos:pos + 4] == b"MTrk", f"track expected at {pos}"
    end = pos + 8 + struct.unpack(">I", data[pos + 4:pos + 8])[0]
    pos += 8
    tracks += 1
    time, on, playing, name, tempo, status, ended = 0, 0, {}, "", [], 0, False

    def number():
        global pos
        value = 0
        while True:
            byte = data[pos]
            pos += 1
            value = value << 7 | byte & 0x7F
            if byte < 0x80:
                return value

    while pos < end:
        assert not ended, "event after the end of the track"
        time += number()
        if data[pos] >= 0x80:
            status = data[pos]
            pos += 1
        assert status >= 0x80, "running status without status"
        if status == 0xFF:
            meta = data[pos]
            pos += 1
            length = number()
            text = data[pos:pos + length]
            pos += length
            if meta == 3:
                name = text.decode("utf-8")
            elif meta == 0x51:
                tempo.append(round(60e6 / int.from_bytes(text, "big"), 2))
            ended = meta == 0x2F
        elif status in (0xF0, 0xF7):
            length = number()
            pos += length
        else:
            values = data[pos:pos + (1 if status & 0xF0 in (0xC0, 0xD0) else 2)]
            pos += len(values)
            assert max(values) < 0x80, "data byte"
            channel, event = status & 15, status & 0xF0
            if event == 0xC0:
                programs.add(values[0] + 1)
            elif event in (0x80, 0x90):
                key = channel, values[0]
                if event == 0x90 and values[1]:
                    on += 1
                    playing[key] = playing.get(key, 0) + 1
                    if channel == 9:
                        drums.add(values[0])
                elif playing.get(key):
                    playing[key] -= 1
    assert pos == end and ended, "end of the track"
    assert not any(playing.values()), f"{name}: notes that never end {playing}"
    notes += on
    lengths.add(time)
    print(f"{name!r}: {on} notes, {time / ppq:.1f} beats" + (f", tempo {tempo}" if tempo else ""))
assert tracks == count, "number of tracks"
assert notes, "no notes"
assert max(lengths) - min(lengths) <= 2, "tracks of different lengths"
print(f"{tracks} tracks, {notes} notes, programs {sorted(programs)}, percussion {sorted(drums)}")
if len(sys.argv) > 2:
    assert int(sys.argv[2]) in programs and int(sys.argv[3]) in drums, "chosen sounds"

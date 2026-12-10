#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Writes the Phase 5 demo MIDI suite (resources/midi/demo/*.mid), no dependencies.

Each file exercises part of the performance layer (docs/design/performance.md):
  walking.mid             F blues walking line: pizz, ghost notes, hammer-ons, mod-wheel vibrato
  rockabilly_notes.mid    slap notes on the beats only: play with Slap Groove Single / Double / Triplet
  rockabilly_explicit.mid the same line with hand slaps written out on keys C6–D#6
  ballad.mid              slow line: slides, scoops (F0 held), a fall-off (F#0), vibrato, pitch bend
  techniques.mid          keyswitch tour, hammer/pull, double stops, CC20 string select, sustain, program change
  mpe.mid                 MPE (lower zone): per-note bend slides and pressure vibrato on member channels
"""
import os
import struct
import sys

PPQ = 480
KS = {"pizz": 12, "thumb": 13, "slap": 14, "snap": 15, "ghost": 16}
SCOOP, FALL = 17, 18
PALM, PALM2, FINGERS, FINGERS2, HEEL = 84, 85, 86, 87, 88


class Track:
    def __init__(self, bpm, num=4, den=4):
        self.events = []  # (tick, order, bytes)
        self.order = 0
        self.meta(0, 0x51, struct.pack(">I", int(round(60e6 / bpm)))[1:])
        self.meta(0, 0x58, bytes([num, {2: 1, 4: 2, 8: 3}[den], 24, 8]))

    def add(self, beat, data):
        self.events.append((int(round(beat * PPQ)), self.order, bytes(data)))
        self.order += 1

    def meta(self, beat, kind, payload):
        self.add(beat, bytes([0xFF, kind]) + vlq(len(payload)) + payload)

    def note(self, beat, length, key, vel, ch=0):
        self.add(beat, [0x90 | ch, key, max(1, min(127, int(vel)))])
        self.add(beat + length, [0x80 | ch, key, 64])

    def cc(self, beat, num, val, ch=0):
        self.add(beat, [0xB0 | ch, num, max(0, min(127, int(val)))])

    def bend(self, beat, value, ch=0):  # value −1 … 1
        v = max(0, min(16383, int(round((value + 1.0) * 8192))))
        self.add(beat, [0xE0 | ch, v & 0x7F, v >> 7])

    def pressure(self, beat, val, ch=0):
        self.add(beat, [0xD0 | ch, max(0, min(127, int(val)))])

    def program(self, beat, prog, ch=0):
        self.add(beat, [0xC0 | ch, prog])

    def write(self, path):
        evs = sorted(self.events, key=lambda e: (e[0], e[1]))
        body, last = b"", 0
        for tick, _, data in evs:
            body += vlq(tick - last) + data
            last = tick
        body += vlq(PPQ) + b"\xFF\x2F\x00"
        with open(path, "wb") as f:
            f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, PPQ))
            f.write(b"MTrk" + struct.pack(">I", len(body)) + body)


def vlq(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append(0x80 | (n & 0x7F))
        n >>= 7
    return bytes(reversed(out))


def walking():
    t = Track(132)
    t.note(0, 0.1, KS["pizz"], 100)
    line = [29, 33, 36, 38, 39, 38, 36, 34, 29, 33, 36, 39, 41, 39, 38, 36,
            34, 38, 41, 40, 39, 37, 35, 33, 29, 31, 33, 36, 38, 36, 34, 33]
    beat = 0.0
    for i, n in enumerate(line):
        vel = 110 if i % 4 == 0 else 80 + 10 * (i % 2)
        t.note(beat, 0.9, n, vel)
        if i in (6, 14, 22):  # ghost-note pickup on the "and"
            t.note(beat + 0.66, 0.2, n - 1, 8)
        beat += 1.0
    # hammer-on: C2 → D2 overlapped (legato within 2 semitones)
    t.note(beat, 0.6, 36, 95)
    t.note(beat + 0.5, 0.45, 38, 90)
    beat += 1.0
    # final root, mod-wheel vibrato fading in
    t.note(beat, 3.5, 29, 115)
    for k in range(12):
        t.cc(beat + 0.5 + 0.2 * k, 1, 10 * k)
    t.cc(beat + 4.0, 1, 0)
    return t


ROCKABILLY = [[28, 32, 35, 37], [28, 32, 35, 37], [33, 37, 40, 42], [28, 32, 35, 37],
              [35, 39, 42, 44], [33, 37, 40, 42], [28, 32, 35, 37], [35, 34, 33, 32]]


def rockabilly(explicit):
    t = Track(168)
    t.note(0, 0.1, KS["slap"], 100)
    beat = 0.0
    for bar in ROCKABILLY:
        for i, n in enumerate(bar):
            t.note(beat, 0.45, n, 110 if i == 0 else 95)
            if explicit:
                t.note(beat + 0.5, 0.05, FINGERS if i % 2 else PALM, 100 if i % 2 else 85)
                t.note(beat + 0.75, 0.05, FINGERS, 60)
            beat += 1.0
    t.note(beat - 0.1, 0.05, KS["snap"], 100)
    t.note(beat, 2.0, 28, 127)
    return t


def ballad():
    t = Track(72)
    t.note(0, 0.1, KS["pizz"], 100)
    beat = 0.0
    # Slow line with long slides (legato > 2 semitones → slide in Auto legato style)
    t.note(beat, 2.2, 31, 100)            # G1
    t.note(beat + 2.0, 1.2, 36, 90)       # slide up to C2 (overlap)
    beat += 3.0
    t.note(beat, 0.2, SCOOP, 100)         # F0 held: scoop into the next note
    t.note(beat + 0.1, 1.8, 41, 105)      # F2 scooped
    beat += 2.0
    t.note(beat, 1.8, 38, 95)             # D2 with vibrato
    for k in range(10):
        t.cc(beat + 0.4 + 0.12 * k, 1, 12 * k)
    t.cc(beat + 1.8, 1, 0)
    beat += 2.0
    # pitch-bend gesture (whole-tone bend range 2)
    t.note(beat, 1.9, 33, 100)            # A1
    for k in range(9):
        t.bend(beat + 0.6 + 0.05 * k, 0.5 * k / 8)  # up a semitone
    t.bend(beat + 1.95, 0.0)
    beat += 2.0
    t.note(beat, 1.5, 36, 95)             # C2 slides down to G1
    t.note(beat + 1.4, 1.5, 31, 90)
    beat += 3.0
    t.note(beat, 2.0, FALL, 100)          # F#0 held: the last note falls off
    t.note(beat, 1.5, 40, 110)            # E2 … falls
    return t


def techniques():
    t = Track(100)
    beat = 0.0
    for name in ("pizz", "thumb", "slap", "snap", "ghost"):
        t.note(beat, 0.1, KS[name], 100)
        t.note(beat, 0.9, 33, 100)
        t.note(beat + 1, 0.9, 40, 100)
        beat += 2.0
    t.note(beat, 0.1, KS["pizz"], 100)
    # hammer-on / pull-off pairs (overlapping notes, ≤ 2 semitones)
    for lo, hi in ((36, 38), (43, 45)):
        t.note(beat, 0.6, lo, 100)
        t.note(beat + 0.5, 0.6, hi, 90)        # hammer-on
        t.note(beat + 1.0, 0.6, lo, 80)        # pull-off (overlaps hi)
        beat += 2.0
    # double stops: fifth and tenth
    t.note(beat, 1.5, 33, 100); t.note(beat, 1.5, 40, 95)
    beat += 2.0
    t.note(beat, 1.5, 31, 100); t.note(beat, 1.5, 47, 95)
    beat += 2.0
    # the same D2 on the D (open), A and E strings (CC20 string select)
    for s in (3, 2, 1):
        t.cc(beat - 0.05, 20, s)
        t.note(beat, 0.9, 38, 100)
        beat += 1.0
    t.cc(beat - 0.05, 20, 0)
    # sustain pedal: released notes keep ringing until the pedal lifts
    t.cc(beat - 0.05, 64, 127)
    for n in (28, 35, 40, 44):
        t.note(beat, 0.3, n, 95)
        beat += 0.5
    t.cc(beat + 1.0, 64, 0)
    beat += 2.0
    # program change 2 = slap, then 0 = pizz
    t.program(beat - 0.05, 2)
    t.note(beat, 0.5, 33, 110)
    t.program(beat + 0.95, 0)
    t.note(beat + 1, 1.5, 33, 100)
    return t


def mpe():
    t = Track(90)
    # MPE configuration message (RPN 6, lower zone, 15 member channels) on the master channel
    for num, val in ((101, 0), (100, 6), (6, 15)):
        t.cc(0, num, val, ch=0)
    t.note(0.1, 0.1, KS["pizz"], 100, ch=0)
    beat = 0.5
    # member channels 2.. (index 1..): bend range 48 semitones; 2 semitones = 2/48 of full scale
    t.bend(beat - 0.01, 0.0, ch=1)
    t.note(beat, 2.5, 33, 100, ch=1)          # A1, slides up 2 semitones by bend
    for k in range(11):
        t.bend(beat + 1.0 + 0.03 * k, (2.0 / 48.0) * k / 10, ch=1)
    beat += 3.0
    t.bend(beat - 0.01, 0.0, ch=2)
    t.note(beat, 3.0, 40, 100, ch=2)          # E2 with pressure vibrato
    for k in range(16):
        t.pressure(beat + 0.5 + 0.1 * k, 8 * k, ch=2)
    t.pressure(beat + 3.0, 0, ch=2)
    beat += 3.5
    # two notes, different strings and different bends at the same time
    t.bend(beat - 0.01, 0.0, ch=3); t.bend(beat - 0.01, 0.0, ch=4)
    t.note(beat, 2.0, 31, 100, ch=3)
    t.note(beat, 2.0, 43, 95, ch=4)
    for k in range(11):
        t.bend(beat + 0.8 + 0.04 * k, (-1.0 / 48.0) * k / 10, ch=3)
        t.bend(beat + 0.8 + 0.04 * k, (1.0 / 48.0) * k / 10, ch=4)
    return t


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        os.path.dirname(__file__), "..", "..", "resources", "midi", "demo")
    os.makedirs(out, exist_ok=True)
    files = {
        "walking.mid": walking(),
        "rockabilly_notes.mid": rockabilly(False),
        "rockabilly_explicit.mid": rockabilly(True),
        "ballad.mid": ballad(),
        "techniques.mid": techniques(),
        "mpe.mid": mpe(),
    }
    for name, track in files.items():
        track.write(os.path.join(out, name))
        print("wrote", os.path.join(out, name))


if __name__ == "__main__":
    main()

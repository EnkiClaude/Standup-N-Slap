#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Draws the one-page articulation map (docs/articulation-map.pdf).

    python3 tools/make_articulation_map.py [out.pdf]

Keep in step with the MIDI map in source/dsp/include/ssn/BassEngine.h and docs/MANUAL.md §4.
"""
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib.patches import Rectangle  # noqa: E402

LOW, HIGH = 12, 91  # C0 .. G6
NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
BLACK = {1, 3, 6, 8, 10}

INK = "#2b211b"
ZONES = [  # (first, last, colour, label)
    (12, 16, "#e2a93b", "Keyswitches"),
    (17, 18, "#c4733a", "Held: scoop, fall, harmonics"),
    (19, 19, "#e2a93b", ""),  # Arco keyswitch (same colour as the technique keys)
    (20, 20, "#c4733a", ""),  # Harmonics, held
    (21, 23, "#e2a93b", ""),  # Spiccato, Tremolo, Col legno
    (24, 27, "#b7cba9", "Low C ext. / low B"),
    (28, 67, "#7fa36b", "Playing range E1 – G4"),
    (84, 88, "#b4524a", "Hand slaps, knocks"),
    (89, 91, "#8a5a44", ""),  # body knocks
]
KEY_LABELS = {  # single keys, labelled with a callout
    28: "E1 (28)\nopen E", 33: "A1 (33)\nopen A", 38: "D2 (38)\nopen D", 43: "G2 (43)\nopen G",
    67: "G4 (67)\ntop note",
}
GROUPS = [  # dense clusters, labelled with a bracket and an aligned list
    (12, 23, "left", [("C0  (12)", "Pizz"), ("C#0 (13)", "Thumb"), ("D0  (14)", "Slap"), ("D#0 (15)", "Snap"),
                      ("E0  (16)", "Ghost"), ("F0  (17)", "Scoop, hold"), ("F#0 (18)", "Fall, hold"),
                      ("G0  (19)", "Arco"), ("G#0 (20)", "Harmonics, hold"),
                      ("A0  (21)", "Spiccato"), ("A#0 (22)", "Tremolo"), ("B0  (23)", "Col legno (B-1 too)")]),
    (84, 91, "right", [("C6, C#6 (84, 85)", "Palm"), ("D6, D#6 (86, 87)", "Fingers"), ("E6      (88)", "Heel"),
                       ("F6      (89)", "Knock: knuckle"), ("F#6     (90)", "Knock: palm"), ("G6      (91)", "Knock: fingertip")]),
]


def zone_colour(n):
    for a, b, c, _ in ZONES:
        if a <= n <= b:
            return c
    return None


def name(n):
    return f"{NAMES[n % 12]}{n // 12 - 1}"


def draw_keyboard(ax):
    whites = [n for n in range(LOW, HIGH + 1) if n % 12 not in BLACK]
    x_of = {}
    for i, n in enumerate(whites):
        x_of[n] = i
        c = zone_colour(n) or "white"
        ax.add_patch(Rectangle((i, 0), 1, 4, facecolor=c, edgecolor=INK, lw=0.6))
        if n % 12 == 0:
            ax.text(i + 0.5, 0.25, name(n), ha="center", va="bottom", fontsize=6.5, color=INK)
    for n in range(LOW, HIGH + 1):
        if n % 12 in BLACK:
            x = x_of[n - 1] + 0.68
            x_of[n] = x - 0.18
            c = zone_colour(n)
            ax.add_patch(Rectangle((x, 1.55), 0.64, 2.45, facecolor=c if c else INK,
                                   edgecolor=INK, lw=0.6, zorder=3))
            if c:
                ax.add_patch(Rectangle((x, 1.55), 0.64, 2.45, facecolor="none", edgecolor=INK,
                                       lw=0.6, hatch="////", zorder=4))
    for n, label in KEY_LABELS.items():
        cx = x_of[n] + 0.5
        ax.plot([cx, cx], [4.0, 4.4], color=INK, lw=0.5)
        ax.text(cx, 4.5, label, ha="center", va="bottom", fontsize=7, color=INK, linespacing=1.1)
    for first, last, side, rows in GROUPS:
        x0, x1 = x_of[first] + 0.05, x_of[last] + 0.95
        ax.plot([x0, x0, x1, x1], [4.15, 4.4, 4.4, 4.15], color=INK, lw=0.7)
        width = max(len(k) for k, _ in rows)
        lines = [f"{k.ljust(width)}  {v}" for k, v in rows]
        label = "\n".join(lines)
        size = 7 if len(rows) <= 10 else 6  # long lists smaller, clear of the title
        ax.text(x0 if side == "left" else x1, 4.55, label, ha=side, va="bottom", fontsize=size, color=INK,
                linespacing=1.15, family="DejaVu Sans Mono", multialignment="left")
    ax.set_xlim(-0.5, len(whites) + 0.5)
    ax.set_ylim(-1.2, 8.6)
    ax.axis("off")
    for k, (a, b, c, label) in enumerate([z for z in ZONES if z[3]]):
        x = 1 + k * 9.6
        ax.add_patch(Rectangle((x, -1.05), 0.9, 0.6, facecolor=c, edgecolor=INK, lw=0.5))
        ax.text(x + 1.2, -0.75, label, va="center", fontsize=8, color=INK)


def table(ax, title, rows, col_w):
    ax.axis("off")
    ax.set_xlim(0, 1)
    ax.set_ylim(0, 1)
    ax.text(0, 0.98, title, fontsize=10, weight="bold", color="#9a6a1c", va="top")
    y = 0.86
    step = min(0.075, 0.84 / max(len(rows), 1))
    for left, right in rows:
        ax.text(0, y, left, fontsize=7.6, weight="bold", color=INK, va="top")
        ax.text(col_w, y, right, fontsize=7.6, color=INK, va="top", wrap=True)
        y -= step


def main(out):
    fig = plt.figure(figsize=(11.69, 8.27))  # A4 landscape
    fig.patch.set_facecolor("white")
    fig.text(0.04, 0.95, "Standup-N-Slap — articulation map", fontsize=18, weight="bold", color=INK)
    fig.text(0.04, 0.92, "Scientific pitch: middle C = C4 = MIDI 60. In hosts that call MIDI 60 “C3”, "
             "every name here is an octave lower.", fontsize=8.5, color="#6b5a4c")

    draw_keyboard(fig.add_axes([0.03, 0.55, 0.94, 0.35]))

    table(fig.add_axes([0.04, 0.05, 0.29, 0.46]), "Notes & techniques", [
        ("Keyswitch", "sets the technique of the following notes"),
        ("Pizz", "side of the finger: round jazz pluck"),
        ("Thumb", "soft and dark"),
        ("Slap", "string snaps back onto the board: pitched click"),
        ("Snap", "pulled further, harder release, longer buzz"),
        ("Ghost", "muted, pitch-less thud"),
        ("Arco", "bowed; overlap = slur, else bow change"),
        ("Spicc. / Trem.", "bounced stroke / fast bow changes"),
        ("Col legno", "struck with the stick: quiet knock"),
        ("Low velocity", "pizz / thumb below Ghost Below become ghosts"),
        ("Overlap", "legato: slide, hammer-on or pull-off"),
        ("Together", "double stop on separate strings"),
        ("Scoop (hold)", "next notes slide up into pitch"),
        ("Fall (hold)", "notes released now slide down"),
        ("Harmonics (hold)", "next notes: natural / artificial harmonics"),
    ], 0.31)

    table(fig.add_axes([0.36, 0.05, 0.29, 0.46]), "Controllers", [
        ("CC1 / AT", "vibrato amount (mod wheel, aftertouch)"),
        ("CC11 / CC2", "arco: bow speed (dynamics, swells)"),
        ("Pitch bend", "± Pitch-Bend Range (default 2 st)"),
        ("CC20", "force string: 0 auto, 1 E, 2 A, 3 D, 4 G, 5 B"),
        ("CC32", "technique: 9 equal bins, Pizz → Col legno"),
        ("Prog. change", "0–8: the techniques in keyswitch order"),
        ("CC64", "sustain: releases wait for the pedal"),
        ("CC74", "pluck position of next notes (up = bridge)"),
        ("CC120 / 123", "all sound off / all notes off"),
        ("MPE", "per-note bend, pressure = vibrato, CC74"),
        ("By channel", "ch 1–5 (2–6 with MPE) = strings E A D G B"),
        ("CLAP expr.", "tuning, vibrato, pressure, brightness"),
    ], 0.27)

    table(fig.add_axes([0.68, 0.05, 0.29, 0.46]), "Slap groove & hand slaps", [
        ("Hand slaps", "C6–E6, velocity = force; mute the strings"),
        ("Slap Mute", "100 % = choked chuck, less lets notes ring"),
        ("Groove", "adds hand slaps after each note, host tempo"),
        ("Single", "one slap on the off-beat (Swing moves it)"),
        ("Double", "two slaps: the classic rockabilly"),
        ("Triplet", "two slaps on the triplet"),
        ("Swing", "light grace slap, then the main one"),
        ("Accent 2 & 4", "slaps on beats 2 and 4 are harder"),
        ("Alternate", "palm, then fingers"),
        ("Cancel", "the next note or a slap key cancels pending"),
        ("Humanise", "small, repeatable variation of every note"),
    ], 0.27)

    fig.savefig(out)
    print("wrote", out)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "docs/articulation-map.pdf")

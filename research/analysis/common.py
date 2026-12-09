"""Shared helpers for the Standup-N-Slap analysis scripts.

Everything here is deliberately small and dependency-light (numpy, scipy,
soundfile; ffmpeg only for MP3) so the same code runs on reference
recordings and on synthetic renders from research/prototypes/.
"""
from __future__ import annotations

import io
import os
import re
import shutil
import subprocess

import numpy as np
import soundfile as sf

AUDIO_EXTS = (".wav", ".flac", ".aif", ".aiff", ".ogg", ".mp3")

# Categorical palette (fixed order, never cycled) for all diagnostic plots.
PALETTE = ["#257de0", "#f47230", "#00b894", "#f2a600",
           "#ee7fac", "#008a17", "#6a4ce2", "#ec4647"]
TEXT_SECONDARY = "#6b6b6b"
GRID = "#e4e4e4"

NOTE_PC = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 11}


def load_audio(path: str, mono: bool = True) -> tuple[np.ndarray, int]:
    """Load an audio file as float64 in [-1, 1].

    WAV/FLAC/AIFF/OGG go through libsndfile. MP3 is decoded with ffmpeg if
    libsndfile in this environment lacks MPEG support. Stereo is summed to
    mono (mean) unless ``mono=False``.
    """
    ext = os.path.splitext(path)[1].lower()
    try:
        x, fs = sf.read(path, dtype="float64", always_2d=True)
    except Exception:
        if ext != ".mp3" or shutil.which("ffmpeg") is None:
            raise
        raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", path, "-f", "wav",
                              "-acodec", "pcm_f32le", "-"],
                             capture_output=True, check=True).stdout
        x, fs = sf.read(io.BytesIO(raw), dtype="float64", always_2d=True)
    if mono:
        x = x.mean(axis=1)
    return x, int(fs)


def midi_to_hz(m: float, a4: float = 440.0) -> float:
    return a4 * 2.0 ** ((m - 69.0) / 12.0)


def hz_to_midi(f: float, a4: float = 440.0) -> float:
    return 69.0 + 12.0 * np.log2(f / a4)


def cents(f: float | np.ndarray, ref: float | np.ndarray) -> np.ndarray:
    return 1200.0 * np.log2(np.asarray(f) / np.asarray(ref))


def note_name_to_midi(name: str, octave_offset: int = 0) -> int:
    """'E1' / 'f#2' / 'As1' / 'bb2' / 'Cs3' -> MIDI number (C4 = 60).

    ``octave_offset`` corrects libraries whose octave labels are shifted from
    scientific pitch (e.g. Sneakybass labels C1 as 'c2' -> offset -1).
    """
    m = re.fullmatch(r"([A-Ga-g])(#|s|b)?(-?\d)", name.strip())
    if not m:
        raise ValueError(f"cannot parse note name {name!r}")
    pc = NOTE_PC[m.group(1).lower()]
    acc = m.group(2)
    if acc in ("#", "s"):
        pc += 1
    elif acc == "b":
        pc -= 1
    octave = int(m.group(3)) + octave_offset
    return 12 * (octave + 1) + pc


def db(x, floor: float = 1e-12):
    return 20.0 * np.log10(np.maximum(np.abs(x), floor))


def rms_envelope(x: np.ndarray, fs: int, win_s: float = 0.005,
                 hop_s: float = 0.001) -> tuple[np.ndarray, np.ndarray]:
    """Frame-wise RMS. Returns (times of frame centres, rms)."""
    win = max(1, int(round(win_s * fs)))
    hop = max(1, int(round(hop_s * fs)))
    if len(x) < win:
        return np.array([0.0]), np.array([np.sqrt(np.mean(x ** 2))])
    c = np.concatenate([[0.0], np.cumsum(x ** 2)])
    starts = np.arange(0, len(x) - win + 1, hop)
    e = (c[starts + win] - c[starts]) / win
    t = (starts + win / 2.0) / fs
    return t, np.sqrt(np.maximum(e, 0.0))


def to_jsonable(obj):
    """Recursively convert numpy scalars/arrays and NaN to JSON-friendly types."""
    if isinstance(obj, dict):
        return {str(k): to_jsonable(v) for k, v in obj.items()}
    if isinstance(obj, (list, tuple)):
        return [to_jsonable(v) for v in obj]
    if isinstance(obj, np.ndarray):
        return [to_jsonable(v) for v in obj.tolist()]
    if isinstance(obj, (np.floating, float)):
        v = float(obj)
        return None if not np.isfinite(v) else round(v, 6)
    if isinstance(obj, (np.integer,)):
        return int(obj)
    if isinstance(obj, (np.bool_,)):
        return bool(obj)
    return obj

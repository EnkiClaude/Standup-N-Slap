"""Synthetic test signals with known parameters (used by test_analysis.py).

- ``inharmonic_pluck``: sum of stiff-string partials f_n = n f0 sqrt(1+Bn^2)
  with per-partial T60 from T60(f) = T0/(1+(f/fc)^p), optional two-stage
  decay (fast + slow component) and optional exponential pitch glide.
- ``click_train``: a pitched rattle - decaying broadband bursts repeating at
  the string period, as produced by a slap pull hitting the fingerboard.
"""
from __future__ import annotations

import numpy as np


def t60_law(f, T0=3.0, fc=300.0, p=1.5):
    return T0 / (1.0 + (np.asarray(f) / fc) ** p)


def inharmonic_pluck(f0=41.2, B=2e-4, fs=44100, dur=4.0, n_partials=30,
                     T0=3.0, fc=300.0, p=1.5, two_stage=None,
                     glide_cents=0.0, glide_tau=0.1, amp_rolloff=1.0,
                     noise_db=-90.0, seed=0, pre_silence=0.05):
    """Return (x, fs, truth) for a synthetic plucked note.

    two_stage: None or dict(frac_fast=0.9, t60_fast_scale=0.15) -> each
    partial is the sum of a fast component (T60 * t60_fast_scale, carrying
    ``frac_fast`` of the initial amplitude) and a slow one (T60 nominal).
    glide: instantaneous frequency multiplied by 2^(c(t)/1200),
    c(t) = glide_cents * exp(-t / glide_tau).
    """
    rng = np.random.default_rng(seed)
    n_pre = int(pre_silence * fs)
    t = np.arange(int(dur * fs)) / fs
    if glide_cents:
        c = glide_cents * np.exp(-t / glide_tau)
        # integral of 2^(c/1200) - 1 for the phase correction
        ratio = 2.0 ** (c / 1200.0)
        cum = np.cumsum(ratio) / fs
    else:
        cum = t
    x = np.zeros_like(t)
    t60s, freqs = [], []
    for n in range(1, n_partials + 1):
        fn = n * f0 * np.sqrt(1 + B * n * n)
        if fn > fs / 2 - 500:
            break
        T = float(t60_law(fn, T0, fc, p))
        a = 1.0 / n ** amp_rolloff
        ph = rng.uniform(0, 2 * np.pi)
        tau = T / np.log(1000.0)  # amplitude e-fold time (60 dB = factor 1000)
        if two_stage:
            ff = two_stage.get("frac_fast", 0.9)
            tauf = tau * two_stage.get("t60_fast_scale", 0.15)
            env = a * (ff * np.exp(-t / tauf) + (1 - ff) * np.exp(-t / tau))
        else:
            env = a * np.exp(-t / tau)
        x += env * np.sin(2 * np.pi * fn * cum + ph)
        t60s.append(T)
        freqs.append(fn)
    x /= np.max(np.abs(x))
    x *= 0.5
    x += 10 ** (noise_db / 20) * rng.standard_normal(len(x))
    x = np.concatenate([10 ** (noise_db / 20) * rng.standard_normal(n_pre), x])
    truth = {"f0": f0, "B": B, "t60": dict(zip(range(1, len(t60s) + 1), t60s)),
             "freqs": freqs, "onset": pre_silence, "glide_cents": glide_cents,
             "glide_tau": glide_tau}
    return x, fs, truth


def click_train(f0=55.0, fs=44100, n_hits=4, hit_decay=0.6, burst_ms=1.5,
                click_rel_db=-10.0, note=True, dur=1.5, seed=1, pre_silence=0.05,
                band=(2000.0, 9000.0)):
    """A note plus a pitched rattle: ``n_hits`` broadband bursts spaced by the
    string period T = 1/f0, each ``hit_decay`` times the previous, band-limited
    to ``band``. The click RMS (over the click duration) is ``click_rel_db``
    relative to the peak RMS of the note (50 ms windows).
    """
    from scipy import signal
    rng = np.random.default_rng(seed)
    n = int(dur * fs)
    n_pre = int(pre_silence * fs)
    tone = np.zeros(n)
    if note:
        tone, _, _ = inharmonic_pluck(f0=f0, B=0.0, fs=fs, dur=dur, T0=1.5,
                                      fc=400, p=1.5, noise_db=-120, pre_silence=0)
        tone = tone[:n]
    T = 1.0 / f0
    bl = int(burst_ms * 1e-3 * fs)
    clicks = np.zeros(n)
    sos = signal.butter(4, band, btype="band", fs=fs, output="sos")
    for k in range(n_hits):
        s = int(round(k * T * fs))
        if s + bl >= n:
            break
        b = rng.standard_normal(bl) * np.hanning(bl)
        clicks[s:s + bl] += (hit_decay ** k) * b
    clicks = signal.sosfilt(sos, clicks)
    click_dur = (n_hits - 1) * T + burst_ms * 1e-3
    # level calibration
    if note:
        win = int(0.05 * fs)
        c = np.convolve(tone ** 2, np.ones(win) / win, mode="valid")
        note_peak_rms = np.sqrt(c.max())
    else:
        note_peak_rms = 0.5
    seg = clicks[:int(click_dur * fs) + bl]
    click_rms = np.sqrt(np.mean(seg ** 2))
    clicks *= note_peak_rms * 10 ** (click_rel_db / 20) / click_rms
    x = tone + clicks
    x = np.concatenate([np.zeros(n_pre), x]) + 1e-6 * rng.standard_normal(n + n_pre)
    truth = {"f0": f0, "period": T, "n_hits": n_hits, "click_dur": click_dur,
             "click_rel_db": click_rel_db, "onset": pre_silence, "band": band}
    return x, fs, truth

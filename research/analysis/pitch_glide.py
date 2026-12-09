"""Pitch glide (tension-modulation) analysis of plucked notes.

A hard pluck stretches the string, raising the tension and therefore the
pitch; as the amplitude decays the pitch relaxes towards nominal. We measure
the instantaneous f0 over the first ~500 ms and fit

    c(t) = c0 * exp(-t / tau) + c_inf        (cents, t from onset)

Method: each of the strongest low partials n (default: choose among 1..8)
is isolated with a zero-phase 6th-order band-pass of +/-0.35 f0 around its stiff-string
frequency, the instantaneous frequency is taken from the analytic signal,
divided by n sqrt(1+Bn^2), and the per-partial estimates are combined per
frame by an amplitude^2-weighted median. Time resolution is limited by the
band-pass (settling ~1.5 periods), so the fit starts 2 periods (49 ms at
E1, 20 ms at G2) after the onset and is extrapolated back to t = 0 (``glide_cents`` = c0 + c_inf
relative to the late pitch c_inf, i.e. the offset at the onset is c0).

CLI: ``python pitch_glide.py file.wav --f0 41.2``.
"""
from __future__ import annotations

import argparse
import json
import sys

import numpy as np
from scipy import optimize, signal

try:
    from . import common, partials
except ImportError:  # run as a script
    import common  # type: ignore
    import partials  # type: ignore


def _weighted_median(v, w):
    o = np.argsort(v)
    v, w = v[o], w[o]
    c = np.cumsum(w)
    return v[np.searchsorted(c, 0.5 * c[-1])]


def f0_trajectory(x: np.ndarray, fs: int, f0: float, B: float = 0.0,
                  onset: float = 0.0, t_max: float = 0.6,
                  partial_set=None, n_use: int = 4, hop_s: float = 0.002,
                  bw: float = 0.35) -> dict:
    """Instantaneous f0 trajectory (Hz) from onset to onset + t_max.

    partial_set: explicit partial numbers, or None to pick the ``n_use``
    strongest among 1..8 (by band energy in the first 300 ms).
    """
    B = max(0.0, B if np.isfinite(B) else 0.0)
    pad = 0.3
    i0 = max(0, int((onset - 0.05) * fs))
    i1 = min(len(x), int((onset + t_max + pad) * fs))
    seg = x[i0:i1]
    t_seg = np.arange(len(seg)) / fs + i0 / fs - onset
    cand = partial_set or [n for n in range(1, 9)
                           if partials.partial_freq(n, f0, B) + bw * f0 < fs / 2]
    bands = {}
    for n in cand:
        fc = partials.partial_freq(n, f0, B)
        lo, hi = max(5.0, fc - bw * f0), fc + bw * f0
        sos = signal.butter(6, [lo, hi], btype="band", fs=fs, output="sos")
        y = signal.sosfiltfilt(sos, seg)
        a = signal.hilbert(y)
        amp = np.abs(a)
        ph = np.unwrap(np.angle(a))
        inst = np.gradient(ph) * fs / (2 * np.pi)
        bands[n] = (amp, inst / (n * np.sqrt(1 + B * n * n)))
    if partial_set is None:
        win = (t_seg >= 0) & (t_seg < 0.3)
        energy = {n: float(np.sum(bands[n][0][win] ** 2)) for n in bands}
        cand = sorted(energy, key=energy.get, reverse=True)[:n_use]
    hop = max(1, int(hop_s * fs))
    L = max(hop, int(fs * 1.0 / f0))  # one-period smoothing window
    centres = np.arange(0, len(seg) - L, hop) + L // 2
    tt = t_seg[centres]
    keep = (tt >= 0) & (tt <= t_max)
    centres, tt = centres[keep], tt[keep]
    F = np.zeros((len(cand), len(centres)))
    W = np.zeros_like(F)
    for i, n in enumerate(cand):
        amp, f_n = bands[n]
        w2 = amp ** 2
        cw = np.concatenate([[0], np.cumsum(w2)])
        cf = np.concatenate([[0], np.cumsum(w2 * f_n)])
        a0, a1 = centres - L // 2, centres + L // 2
        sw = cw[a1] - cw[a0]
        F[i] = (cf[a1] - cf[a0]) / np.maximum(sw, 1e-30)
        W[i] = sw / L
    # drop very weak partial-frames (> 30 dB below the strongest)
    W[W < W.max(axis=0, keepdims=True) * 1e-3] = 0
    f_comb = np.array([_weighted_median(F[:, j], W[:, j] + 1e-30) for j in range(F.shape[1])])
    return {"t": tt, "f0": f_comb, "per_partial": F, "weights": W, "partials": cand}


def fit_glide(t: np.ndarray, cents_tr: np.ndarray, t_min: float, t_max: float = 0.5) -> dict:
    """Least-squares fit c(t) = c0 exp(-t/tau) + c_inf on [t_min, t_max]."""
    m = (t >= t_min) & (t <= t_max) & np.isfinite(cents_tr)
    out = {"c0": np.nan, "tau_s": np.nan, "c_inf": np.nan, "resid_cents_rms": np.nan,
           "fit_t_min": t_min, "fit_t_max": t_max}
    if m.sum() < 10:
        return out
    tt, cc = t[m], cents_tr[m]
    c_inf0 = float(np.median(cc[-max(3, len(cc) // 5):]))
    c00 = float(cc[0] - c_inf0)

    def model(p, tt):
        return p[0] * np.exp(-tt / p[1]) + p[2]
    best = None
    for tau0 in (0.02, 0.05, 0.1, 0.2, 0.4):
        try:
            r = optimize.least_squares(lambda p: model(p, tt) - cc,
                                       [c00 * np.exp(tt[0] / tau0), tau0, c_inf0],
                                       bounds=([-300, 0.5 * t_min, -200], [300, 3.0, 200]),
                                       loss="soft_l1", f_scale=1.0)
        except ValueError:
            continue
        if best is None or r.cost < best.cost:
            best = r
    if best is None:
        return out
    c0, tau, c_inf = best.x
    out.update(c0=float(c0), tau_s=float(tau), c_inf=float(c_inf),
               resid_cents_rms=float(np.sqrt(np.mean(best.fun ** 2))))
    return out


def analyze_glide(x: np.ndarray, fs: int, f0: float, B: float = 0.0,
                  onset: float = 0.0, t_max: float = 0.5) -> dict:
    """Trajectory + exponential fit. Cents are relative to ``f0`` (the
    long-window pitch); ``glide_cents`` is the fitted offset at the onset
    relative to the settled pitch (c0), ``final_offset_cents`` = c_inf."""
    tr = f0_trajectory(x, fs, f0, B, onset, t_max=t_max + 0.1)
    c = common.cents(tr["f0"], f0)
    t_min = max(0.015, 2.0 / f0)  # band-pass settling (~2 periods)
    fit = fit_glide(tr["t"], c, t_min, t_max)
    early = (tr["t"] >= t_min) & (tr["t"] < t_min + 0.03)
    late = (tr["t"] > 0.35) & (tr["t"] <= t_max)
    sig = bool(np.isfinite(fit["c0"]) and abs(fit["c0"]) >= 3.0 and fit["tau_s"] < 2.0)
    return {
        "t": tr["t"], "cents": c, "partials_used": tr["partials"],
        "fit": fit,
        "glide_cents": fit["c0"] if sig else 0.0,
        "glide_tau_ms": fit["tau_s"] * 1e3 if sig else np.nan,
        "final_offset_cents": fit["c_inf"],
        "early_offset_cents": float(np.nanmedian(c[early]) - np.nanmedian(c[late])) if early.any() and late.any() else np.nan,
        "significant": sig,
    }


def summary(res: dict) -> dict:
    return common.to_jsonable({k: v for k, v in res.items() if k not in ("t", "cents")})


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file")
    ap.add_argument("--f0", type=float, default=None, help="f0 hint in Hz")
    a = ap.parse_args(argv)
    x, fs = common.load_audio(a.file)
    pr = partials.analyze_partials(x, fs, a.f0)
    res = analyze_glide(x, fs, pr["f0"], pr["B"], pr["onset_s"])
    json.dump(summary(res), sys.stdout, indent=1)
    print()


if __name__ == "__main__":
    main()

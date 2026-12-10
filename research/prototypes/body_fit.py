"""Phase 4 body fit: choose the gains of the modal body (source/dsp/src/BodyModel.cpp) so
the rendered pizz LTAS matches the corpus average.

Method. ltas_fit.py --json gives the averaged LTAS of renders made with a known body
response H0 (the interim BodyFilter) and the corpus LTAS. The bridge-drive LTAS is
estimated as  D = ours - |H0|^2  (band-averaged, dB), and the new body response H(p) is
fitted so that D + |H(p)|^2 matches the corpus from 40 Hz to 5 kHz (level-aligned).
The biquads here are the same RBJ designs as ssn::Biquad, so the fitted constants are
pasted into BodyModel.cpp unchanged; ltas_fit.py then checks the real renders.

Usage: python research/prototypes/body_fit.py base.json [--fs 48000]
"""
from __future__ import annotations

import argparse
import json

import numpy as np
from scipy import optimize, signal


def rbj(kind, fs, f, q, gain_db=0.0):
    w = 2 * np.pi * f / fs
    cw, sw = np.cos(w), np.sin(w)
    al = sw / (2 * q)
    if kind == "lp":
        b = [(1 - cw) / 2, 1 - cw, (1 - cw) / 2]; a = [1 + al, -2 * cw, 1 - al]
    elif kind == "hp":
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]; a = [1 + al, -2 * cw, 1 - al]
    elif kind == "bp":
        b = [al, 0, -al]; a = [1 + al, -2 * cw, 1 - al]
    elif kind == "lowshelf":
        A = 10 ** (gain_db / 40); sq = 2 * np.sqrt(A) * al
        b = [A * ((A + 1) - (A - 1) * cw + sq), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sq)]
        a = [(A + 1) + (A - 1) * cw + sq, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sq]
    else:
        raise ValueError(kind)
    return np.array(b) / a[0], np.array(a) / a[0]


def resp(ba, w):
    return signal.freqz(ba[0], ba[1], worN=w)[1]


# ---- interim body (BodyFilter.cpp, Phase 2/3) -------------------------------------------
OLD_MODES = [(64, 14, 1.0), (101, 20, 0.8), (114, 24, 0.9), (155, 24, 0.6), (208, 18, 0.45),
             (265, 16, 0.35), (340, 14, 0.3), (430, 12, 0.25)]


def h_old(fs, w):
    h = sum(g * resp(rbj("bp", fs, f, q), w) for f, q, g in OLD_MODES)
    h = h + 0.5 * resp(rbj("bp", fs, 520, 0.87), w) + 0.25 * resp(rbj("lp", fs, 2500, 0.7071), w)
    h = h * resp(rbj("hp", fs, 58, 0.5412), w) * resp(rbj("hp", fs, 58, 1.3066), w)
    return h


# ---- new modal body -----------------------------------------------------------------------
# Low modes, named after the violin-family convention used for the double bass
# (Askenfelt 1982; Brown 2004; docs/RESEARCH.md §3): A0 Helmholtz air mode, the first
# corpus bending / top-back pair (B1-, B1+), the top mode T1, and C3.  Frequencies [est]
# are set inside the published ranges; gains are fitted.
LOW_MODES = [("A0", 57.0, 12.0), ("CBR", 82.0, 16.0), ("B1-", 101.0, 20.0), ("B1+", 117.0, 22.0),
             ("T1", 150.0, 22.0), ("C3", 196.0, 18.0), ("M7", 252.0, 16.0), ("M8", 318.0, 15.0),
             ("M9", 395.0, 14.0)]


def tail_modes(n=32, f_lo=430.0, f_hi=7000.0):
    """Dense high-frequency modes: log-spaced with a fixed pseudo-random jitter, Q rising
    slowly with frequency, alternating sign (gives the anti-resonances between peaks)."""
    rng = np.random.default_rng(1958)
    k = np.arange(n)
    f = f_lo * (f_hi / f_lo) ** (k / (n - 1)) * (1 + 0.03 * rng.uniform(-1, 1, n))
    q = 9 + 7 * (k / (n - 1))
    sign = np.where(k % 2 == 0, 1.0, -1.0)
    return f, q, sign


TAIL_NODES = [500.0, 1000.0, 2000.0, 4000.0, 7000.0]


def tail_gain(f, nodes_g):
    """Radiation-weighted gain of a tail mode: log-linear between per-octave nodes."""
    g = list(nodes_g[:len(TAIL_NODES) - 1]) + [0.5 * nodes_g[len(TAIL_NODES) - 2]]  # roll off above 4 kHz
    return float(np.exp(np.interp(np.log(f), np.log(TAIL_NODES), np.log(np.maximum(g, 1e-6)))))


def h_new(fs, w, p, n_tail=32):
    low_g = p[:len(LOW_MODES)]
    nl = len(LOW_MODES)
    tail_nodes = p[nl:nl + len(TAIL_NODES)]
    bridge_g, hp_fc, floor_db, a0_f = p[nl + len(TAIL_NODES):nl + len(TAIL_NODES) + 4]
    freqs = [a0_f] + [f for (_, f, _) in LOW_MODES[1:]]
    h = sum(g * resp(rbj("bp", fs, f, q), w) for f, (_, _, q), g in zip(freqs, LOW_MODES, low_g))
    tf, tq, ts = tail_modes(n_tail)
    for f, q, s in zip(tf, tq, ts):
        g = tail_gain(f, tail_nodes)
        h = h + s * g * resp(rbj("bp", fs, min(f, 0.45 * fs), q), w)
    h = h + bridge_g * resp(rbj("bp", fs, 480.0, 1.2), w)
    h = h * resp(rbj("hp", fs, hp_fc, 0.5412), w) * resp(rbj("hp", fs, hp_fc, 1.3066), w)
    h = h * resp(rbj("lowshelf", fs, 120.0, 0.7071, floor_db), w)
    return h


def band_power_db(h, f, fc, frac=3):
    out = np.empty(len(fc))
    for i, c in enumerate(fc):
        m = (f >= c * 2 ** (-0.5 / frac)) & (f < c * 2 ** (0.5 / frac))
        out[i] = 10 * np.log10(np.mean(np.abs(h[m]) ** 2) + 1e-30)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("base")
    ap.add_argument("--fs", type=float, default=48000)
    ap.add_argument("--base-params", default=None,
                    help="JSON {p: [...]} of the h_new parameters the base renders were made with "
                         "(refinement pass); default: the interim body")
    ap.add_argument("--save", default=None, help="write the fitted parameters as JSON")
    a = ap.parse_args(argv)
    d = json.load(open(a.base))
    fc = np.asarray(d["ours"]["fc"]); ours = np.asarray(d["ours"]["level_db"], float)
    ref = np.asarray(d["ref"]["level_db"], float)
    sel = (fc >= 40) & (fc <= 5000)
    fc, ours, ref = fc[sel], ours[sel], ref[sel]
    f = np.geomspace(30, 7000, 20000)
    w = 2 * np.pi * f / a.fs
    if a.base_params:
        pb = np.asarray(json.load(open(a.base_params))["p"], float)
        drive = ours - band_power_db(h_new(a.fs, w, pb), f, fc)
    else:
        drive = ours - band_power_db(h_old(a.fs, w), f, fc)

    def err(p):
        model = drive + band_power_db(h_new(a.fs, w, p), f, fc)
        e = model - ref
        e = e - np.mean(e)
        smooth = 0.02 * np.diff(p[:len(LOW_MODES)])  # keep neighbouring mode gains similar
        lt = np.log(p[len(LOW_MODES):len(LOW_MODES) + len(TAIL_NODES) - 1])
        return np.concatenate([e, smooth, 0.5 * np.diff(lt, 2)])

    p0 = np.array([1.0, 0.6, 0.8, 0.9, 0.6, 0.45, 0.35, 0.3, 0.25] + [0.05, 0.1, 0.3, 1.0, 1.0] + [0.2, 75.0, 0.0, 60.0])
    lo = np.array([0.02] * len(LOW_MODES) + [1e-4] * len(TAIL_NODES) + [0.0, 45.0, -0.001, 52.0])
    hi = np.array([2.5] * len(LOW_MODES) + [8.0] * len(TAIL_NODES) + [2.0, 100.0, 0.001, 66.0])
    if a.base_params:
        p0 = np.clip(pb, lo + 1e-9, hi - 1e-9)
    r = optimize.least_squares(err, p0, bounds=(lo, hi))
    if a.save:
        json.dump({"p": list(map(float, r.x))}, open(a.save, "w"))
    e = err(r.x)[:len(fc)]
    print("fitted parameters:")
    for (n, fm, q), g in zip(LOW_MODES, r.x[:len(LOW_MODES)]):
        print(f"  {n:4s} {fm:6.1f} Hz Q {q:4.1f}  gain {g:.3f}")
    names = [f"tail@{int(f)}" for f in TAIL_NODES] + ["bridge_gain", "hp_fc", "floor_db", "a0_hz"]
    for n, v in zip(names, r.x[len(LOW_MODES):]):
        print(f"  {n:12s} {v:.4f}")
    print(f"{'fc':>8} {'err':>6}")
    for c, x in zip(fc, e):
        print(f"{c:8.1f} {x:6.2f}")
    print(f"rms {np.sqrt(np.mean(e ** 2)):.2f} dB, max {np.max(np.abs(e)):.2f} dB")
    # C++ tables for BodyModel.h, normalised to A0 = 1
    nl, nt = len(LOW_MODES), len(TAIL_NODES)
    sc = 1.0 / r.x[0]
    print("C++ low modes:")
    freqs = [r.x[nl + nt + 3]] + [fm for (_, fm, _) in LOW_MODES[1:]]
    for (n, _, q), fm, g in zip(LOW_MODES, freqs, r.x[:nl]):
        print(f"        {{ {fm:.1f}f, {q:.1f}f, {g * sc:.4f}f }},  // {n}")
    print("C++ tail modes:")
    tf, tq, ts = tail_modes()
    print(",\n".join(f"        {{ {x:.1f}f, {q:.2f}f, {sg * tail_gain(x, r.x[nl:nl + nt]) * sc:+.5f}f }}"
                      for x, q, sg in zip(tf, tq, ts)))
    print(f"bridge hill gain {r.x[nl + nt] * sc:.4f}, radiation HP {r.x[nl + nt + 1]:.1f} Hz")


if __name__ == "__main__":
    main()

"""Pitch glide (tension-modulation) analysis of plucked notes.

A hard pluck stretches the string, raising the tension and therefore the
pitch; as the amplitude decays the pitch relaxes towards nominal. We measure
the instantaneous f0 over the first ~500 ms and fit

    c(t) = c0 * exp(-t / tau) + c_inf        (cents, t from onset)

Method (heterodyne / phase-vocoder style): each of the strongest low
partials n (default: chosen among 1..8) is shifted to DC by multiplying with
exp(-j 2 pi f_n t), f_n = n f0 sqrt(1+Bn^2), and low-passed with a Hann FIR of
``periods`` (default 3) periods - an FIR has no resonant ringing, and its
sidelobes keep neighbouring partials > 31 dB down. The phase derivative gives
the instantaneous frequency, which is divided by n sqrt(1+Bn^2); per-partial
estimates are amplitude^2-averaged over exactly one period (this cancels the
residual beating with neighbours, which repeats at f0) and combined across
partials with an amplitude^2-weighted median.

The FIR spans 3 periods, so the first ~1.5 periods after the onset mix in
pre-onset signal; the fit therefore starts at t_min = 2 periods (49 ms at
E1, 20 ms at G2) and tau is constrained to >= t_min / 2. Glides with
tau < ~t_min are only seen by their tail and the extrapolated c0 is then
uncertain (tests: +/-4 cents, tau +/-30 % for tau >= 80 ms). ``glide_cents`` is
c0, the extrapolated offset at the onset relative to the settled pitch
c_inf. ``offset_at_t_min_cents`` is the directly observed offset at t_min
(more robust when the true tau is shorter than t_min).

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
                  periods: float = 3.0) -> dict:
    """Instantaneous f0 trajectory (Hz) from onset to onset + t_max.

    partial_set: explicit partial numbers, or None for automatic choice:
    candidates 1..12 within 25 dB of the strongest (energy in the first
    300 ms); each candidate's trajectory "jitter" (median absolute
    frame-to-frame change, cents, after t_min) is measured and the ``n_use``
    smoothest are kept, weighted by amplitude^2 / jitter^2. Real recordings
    show low partials beating against body modes (+/-20-40 c at ~10-15 Hz)
    while higher partials are steady; this choice avoids the beating ones.
    """
    B = max(0.0, B if np.isfinite(B) else 0.0)
    pad = 0.3
    i0 = max(0, int((onset - 0.05) * fs))
    i1 = min(len(x), int((onset + t_max + pad) * fs))
    seg = x[i0:i1]
    t_seg = np.arange(len(seg)) / fs + i0 / fs - onset
    cand = partial_set or [n for n in range(1, 13)
                           if partials.partial_freq(n, f0, B) + f0 < fs / 2]
    L_fir = int(round(periods * fs / f0)) | 1
    h = np.hanning(L_fir)
    h /= h.sum()
    tt_abs = np.arange(len(seg)) / fs
    bands = {}
    for n in cand:
        fc = partials.partial_freq(n, f0, B)
        z = seg * np.exp(-2j * np.pi * fc * tt_abs)
        zf = signal.fftconvolve(z, h, mode="same")
        amp = 2 * np.abs(zf)
        ph = np.unwrap(np.angle(zf))
        inst = fc + np.gradient(ph) * fs / (2 * np.pi)
        bands[n] = (amp, inst / (n * np.sqrt(1 + B * n * n)))
    if partial_set is None:
        win = (t_seg >= 0) & (t_seg < 0.3)
        energy = {n: float(np.sum(bands[n][0][win] ** 2)) for n in bands}
        emax = max(energy.values())
        cand = [n for n in cand if energy[n] > emax * 10 ** (-25 / 10)]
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
    # jitter per partial (cents per frame) after the FIR settling time
    late = tt >= 2.0 / f0
    jit = np.array([np.median(np.abs(np.diff(1200 * np.log2(np.maximum(F[i, late], 1e-9) / f0))))
                    if late.sum() > 3 else 1.0 for i in range(len(cand))])
    jit = np.maximum(jit, 0.02)
    if partial_set is None and len(cand) > n_use:
        keep = np.argsort(jit)[:n_use]
        keep.sort()
        F, W, jit = F[keep], W[keep], jit[keep]
        cand = [cand[i] for i in keep]
    W = W / jit[:, None] ** 2
    # drop very weak partial-frames (> 30 dB below the strongest)
    W[W < W.max(axis=0, keepdims=True) * 1e-3] = 0
    f_comb = np.array([_weighted_median(F[:, j], W[:, j] + 1e-30) for j in range(F.shape[1])])
    return {"t": tt, "f0": f_comb, "per_partial": F, "weights": W, "partials": cand,
            "jitter_cents": jit}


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
                                       bounds=([-300, 0.5 * t_min, -200], [300, 1.0, 200]),  # t_min/2 <= tau <= 1 s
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
    t_min = max(0.015, 2.0 / f0)  # FIR half-length + margin (pre-onset contamination)
    fit = fit_glide(tr["t"], c, t_min, t_max)
    j_min = int(np.argmin(np.abs(tr["t"] - t_min)))
    early = (tr["t"] >= t_min) & (tr["t"] < t_min + 0.03)
    late = (tr["t"] > 0.35) & (tr["t"] <= t_max)
    # significant only if clearly above the trajectory noise and plausible:
    # |c0| >= 3 c, |c0| <= 300 c, tau < 0.8 s (a tau at the 1 s bound means
    # c0 and c_inf are trading off to fit a slow drift), the fit residual is
    # small compared with the glide (rejects fits to beating / noise) and
    # the partials used are steady (median jitter < 1 cent per 2 ms frame)
    sig = bool(np.isfinite(fit["c0"]) and 3.0 <= abs(fit["c0"]) <= 300.0 and
               fit["tau_s"] < 0.8 and
               fit["resid_cents_rms"] < max(2.0, 0.25 * abs(fit["c0"])) and
               np.median(tr["jitter_cents"]) < 1.0)
    return {
        "t": tr["t"], "cents": c, "partials_used": tr["partials"],
        "jitter_cents": tr["jitter_cents"],
        "fit": fit,
        "glide_cents": fit["c0"] if sig else 0.0,
        "glide_tau_ms": fit["tau_s"] * 1e3 if sig else np.nan,
        "final_offset_cents": fit["c_inf"],
        # fitted offset at a fixed 50 ms after onset: comparable across notes
        # and much less sensitive to extrapolation than c0
        "glide_cents_50ms": float(fit["c0"] * np.exp(-0.05 / fit["tau_s"])) if sig else 0.0,
        "offset_at_t_min_cents": float(c[j_min] - np.nanmedian(c[late])) if late.any() else np.nan,
        "t_min_ms": t_min * 1e3,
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

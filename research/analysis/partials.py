"""Partial analysis: f0, inharmonicity, per-partial envelopes and decay (T60).

Pipeline (see ``analyze_partials``):

1. ``estimate_f0`` - harmonic-sum pitch estimate on a long FFT of the quasi-
   stationary part of the note, with a sub-harmonic penalty so that the weak
   fundamental of low bass notes does not make the estimator jump an octave.
   Searches a small grid of inharmonicity values so stiff strings still match.
2. ``measure_peaks`` + ``fit_inharmonicity`` - precise partial frequencies
   (parabolic interpolation of the dB spectrum) fitted to the stiff-string law
   f_n = n f0 sqrt(1 + B n^2) by weighted least squares on (f_n/n)^2 vs n^2.
3. ``track_partials`` - STFT peak tracking guided by the fitted law; gives
   per-partial frequency/amplitude trajectories plus an inter-harmonic noise
   reference for each partial.
4. ``fit_decay`` - robust straight-line fit to the dB envelope (T60), plus a
   continuous two-segment ("hinge") fit that reports the fast and slow slopes
   and the knee time when the decay is clearly two-stage (e.g. the vertical
   polarisation dying faster than the horizontal one).
5. ``fit_t60_curve`` - T60(f) = T0 / (1 + (f/fc)^p) across partials.

CLI: ``python partials.py file.wav [--f0 41.2]`` prints a JSON summary.
"""
from __future__ import annotations

import argparse
import json
import sys

import numpy as np
from scipy import ndimage, optimize, signal

try:
    from . import common
except ImportError:  # run as a script
    import common  # type: ignore


# --------------------------------------------------------------------------
# Onset (simple version; transients.detect_onset is the full one)
# --------------------------------------------------------------------------

def simple_onset(x: np.ndarray, fs: int, thresh_db: float = -30.0) -> float:
    """Time (s) where the 2 ms RMS envelope first exceeds peak + thresh_db."""
    t, e = common.rms_envelope(x, fs, 0.002, 0.0005)
    edb = common.db(e)
    idx = int(np.argmax(edb > edb.max() + thresh_db))
    return float(max(0.0, t[idx] - 0.001))


# --------------------------------------------------------------------------
# Spectral helpers
# --------------------------------------------------------------------------

def _spectrum(seg: np.ndarray, fs: int, pad: int = 4):
    """Hann-windowed, zero-padded magnitude spectrum, amplitude-calibrated so
    that a sinusoid of amplitude A shows a peak of A."""
    w = np.hanning(len(seg))
    nfft = int(2 ** np.ceil(np.log2(len(seg) * pad)))
    X = np.abs(np.fft.rfft(seg * w, nfft)) * 2.0 / w.sum()
    f = np.fft.rfftfreq(nfft, 1.0 / fs)
    return f, X


def _parabolic(mag_db: np.ndarray, k: int) -> tuple[float, float]:
    """Parabolic interpolation around bin k on a dB spectrum.
    Returns (fractional bin offset in [-0.5, 0.5], interpolated peak dB)."""
    if k <= 0 or k >= len(mag_db) - 1:
        return 0.0, float(mag_db[k])
    a, b, c = mag_db[k - 1], mag_db[k], mag_db[k + 1]
    den = a - 2 * b + c
    if den >= 0:
        return 0.0, float(b)
    p = 0.5 * (a - c) / den
    p = float(np.clip(p, -0.5, 0.5))
    return p, float(b - 0.25 * (a - c) * p)


def partial_freq(n, f0, B):
    n = np.asarray(n, dtype=float)
    return n * f0 * np.sqrt(1.0 + B * n ** 2)


# --------------------------------------------------------------------------
# f0 estimate
# --------------------------------------------------------------------------

def estimate_f0(x: np.ndarray, fs: int, f0_hint: float | None = None,
                onset: float | None = None, fmin: float = 25.0,
                fmax: float = 1000.0, hint_range_cents: float = 150.0,
                seg_start: float = 0.08, seg_len: float = 1.2,
                fcap: float = 4000.0) -> dict:
    """Harmonic-sum f0 estimate with sub-harmonic penalty.

    score(c) = mean_k [ P(k c') - P((k - 1/2) c') ]   with c' allowing a
    small B grid, where P is the max-filtered, cube-root-compressed spectrum.
    The *mean* (not sum) over harmonics plus the half-integer penalty makes
    c/2 score about half of c and 2c get penalised by the odd partials, so
    octave errors are rare even when the fundamental is ~20 dB down.
    """
    if onset is None:
        onset = simple_onset(x, fs)
    i0 = int((onset + seg_start) * fs)
    i1 = min(len(x), i0 + int(seg_len * fs))
    if i1 - i0 < int(0.15 * fs):  # very short file: use what we have
        i0 = int(onset * fs)
        i1 = len(x)
    seg = x[i0:i1]
    f, X = _spectrum(seg, fs, pad=4)
    df = f[1]
    S = np.cbrt(X / (X.max() + 1e-20))
    # max filter over ~ +/-1 main-lobe so slightly mistuned partials still hit
    lobe_bins = max(1, int(round(2.0 * fs / len(seg) / df)))
    Smax = ndimage.maximum_filter1d(S, size=2 * lobe_bins + 1)

    if f0_hint:
        r = 2 ** (hint_range_cents / 1200.0)
        cands = f0_hint * 2 ** (np.arange(-hint_range_cents, hint_range_cents + 0.1, 1.0) / 1200.0)
        cands = cands[(cands >= f0_hint / r) & (cands <= f0_hint * r)]
    else:
        cands = fmin * 2 ** (np.arange(0, 1200 * np.log2(fmax / fmin), 2.0) / 1200.0)
    best = (-np.inf, None, 0.0)
    for Bg in (0.0, 1e-4, 3e-4, 1e-3):
        for c in cands:
            K = int(min(15, max(3, fcap // c)))
            k = np.arange(1, K + 1)
            fk = partial_freq(k, c, Bg)
            fh = partial_freq(k - 0.5, c, Bg)
            ok = fk < fs / 2 - 10
            if ok.sum() < 2:
                continue
            P = np.interp(fk[ok], f, Smax)
            Q = np.interp(fh[ok], f, S)
            sc = float(np.mean(P - Q))
            if sc > best[0]:
                best = (sc, c, Bg)
    score, c, Bg = best
    out = {"f0": float(c), "f0_coarse": float(c), "B_grid": Bg, "score": score,
           "segment": (i0 / fs, i1 / fs)}
    # refine: the max-filtered score has a plateau ~ one main lobe wide, so
    # fit the actual partial peaks (stiff-string law) and keep that f0 if
    # it stays close to the coarse value
    pk = measure_peaks(seg, fs, c, Bg, n_max=20, fcap=min(fs / 2 - 100, max(fcap, 25 * c)))
    if len(pk["n"]) >= 3:
        inh = fit_inharmonicity(pk["n"], pk["freq"])
        if np.isfinite(inh["f0"]) and abs(common.cents(inh["f0"], c)) < 60:
            out["f0"] = inh["f0"]
            if np.isfinite(inh["B"]) and inh["B"] > 0:
                out["B_grid"] = float(min(inh["B"], 2e-3))
    return out


# --------------------------------------------------------------------------
# Peak measurement + inharmonicity fit
# --------------------------------------------------------------------------

def measure_peaks(seg: np.ndarray, fs: int, f0: float, B: float = 0.0,
                  n_max: int = 30, search_frac: float = 0.3,
                  min_snr_db: float = 15.0, fcap: float | None = None) -> dict:
    """Find partial peaks near n f0 sqrt(1+Bn^2) in one long spectrum.

    Returns arrays n, freq, amp_db, snr_db (only partials whose peak exceeds
    the inter-harmonic floor by ``min_snr_db``).
    """
    f, X = _spectrum(seg, fs, pad=4)
    Xdb = common.db(X)
    df = f[1]
    fcap = fcap or fs / 2 - 100
    ns, fr, am, sn = [], [], [], []
    for n in range(1, n_max + 1):
        fp = partial_freq(n, f0, B)
        if fp > fcap:
            break
        lo = int(max(1, (fp - search_frac * f0) / df))
        hi = int(min(len(X) - 2, (fp + search_frac * f0) / df))
        if hi <= lo + 2:
            continue
        k = lo + int(np.argmax(Xdb[lo:hi + 1]))
        if k in (lo, hi):  # edge maximum -> not a real peak
            continue
        p, pk = _parabolic(Xdb, k)
        # noise: median level in the gaps either side of the partial
        g1 = slice(int((fp - 0.5 * f0 - 0.15 * f0) / df), int((fp - 0.5 * f0 + 0.15 * f0) / df))
        g2 = slice(int((fp + 0.5 * f0 - 0.15 * f0) / df), int((fp + 0.5 * f0 + 0.15 * f0) / df))
        noise = np.median(np.concatenate([Xdb[g1], Xdb[g2]])) if g1.start > 0 else np.median(Xdb[g2])
        snr = pk - noise
        if snr < min_snr_db:
            continue
        ns.append(n); fr.append((k + p) * df); am.append(pk); sn.append(snr)
    return {"n": np.array(ns, dtype=int), "freq": np.array(fr),
            "amp_db": np.array(am), "snr_db": np.array(sn)}


def fit_inharmonicity(n: np.ndarray, fn: np.ndarray, weights=None,
                      n_iter: int = 6, reject_min_cents: float = 4.0) -> dict:
    """Fit f_n = n f0 sqrt(1 + B n^2).

    Squaring gives (f_n/n)^2 = f0^2 + f0^2 B n^2, linear in n^2, so a
    linear least-squares fit yields f0 and B directly. Real instruments have
    individual partials pulled by body/bridge modes (tens of cents on the
    low strings), so the fit is made robust: after each pass, partials whose
    residual exceeds max(``reject_min_cents``, 3 x 1.4826 x MAD) are dropped
    (at least 4 are kept). ``weights`` defaults to uniform - SNR weighting
    lets one strong but mode-pulled partial dominate.
    """
    n = np.asarray(n, float)
    fn = np.asarray(fn, float)
    w = np.ones_like(n) if weights is None else np.asarray(weights, float)
    keep = np.ones(len(n), bool)
    f0 = B = np.nan

    def solve(k):
        y = (fn[k] / n[k]) ** 2
        A = np.vstack([np.ones(k.sum()), n[k] ** 2]).T
        sw = np.sqrt(w[k])
        coef, *_ = np.linalg.lstsq(A * sw[:, None], y * sw, rcond=None)
        f = float(np.sqrt(max(coef[0], 1e-12)))
        return f, float(coef[1] / coef[0])
    for _ in range(n_iter):
        if keep.sum() < 3:
            break
        f0, B = solve(keep)
        resid = common.cents(fn, partial_freq(n, f0, B))
        mad = np.median(np.abs(resid[keep] - np.median(resid[keep])))
        thr = max(reject_min_cents, 3 * 1.4826 * mad)
        new_keep = np.abs(resid) < thr
        if new_keep.sum() < min(4, len(n)):
            new_keep = np.zeros(len(n), bool)
            new_keep[np.argsort(np.abs(resid))[:min(4, len(n))]] = True
        if np.array_equal(new_keep, keep):
            break
        keep = new_keep
    if keep.sum() >= 3:
        f0, B = solve(keep)
    resid = common.cents(fn, partial_freq(n, f0, B)) if np.isfinite(f0) else np.full(len(n), np.nan)
    return {"f0": f0, "B": B, "n_used": int(keep.sum()),
            "resid_cents_rms": float(np.sqrt(np.mean(resid[keep] ** 2))) if keep.any() else np.nan,
            "used": keep}


# --------------------------------------------------------------------------
# STFT partial tracking
# --------------------------------------------------------------------------

def track_partials(x: np.ndarray, fs: int, f0: float, B: float = 0.0,
                   n_partials: int = 16, periods: float = 4.0,
                   hop_frac: float = 0.25, search_frac: float = 0.25,
                   t_start: float = 0.0) -> dict:
    """Track partials frame by frame.

    Window length = ``periods`` periods of f0 (Hann main lobe half-width =
    2 bins = f0/2 for 4 periods, so neighbouring partials are resolved).
    Each frame searches +/- ``search_frac`` f0 around the predicted partial
    frequency (initially from f0/B, then following the previous frame so
    pitch glides are followed). Frequencies come from parabolic interpolation
    on the dB spectrum. Also records the level halfway between partials as a
    noise reference.
    """
    N = int(round(periods * fs / f0))
    N += N % 2
    hop = max(1, int(N * hop_frac))
    nfft = int(2 ** np.ceil(np.log2(2 * N)))
    w = np.hanning(N)
    scale = 2.0 / w.sum()
    df = fs / nfft
    i_start = int(t_start * fs)
    starts = np.arange(i_start, len(x) - N, hop)
    if len(starts) == 0:
        starts = np.array([0])
        x = np.pad(x, (0, N))
    nmax = int(min(n_partials, np.floor((fs / 2 - f0) / (f0 * np.sqrt(1 + B * n_partials ** 2)))))
    nmax = max(1, nmax)
    F = np.full((nmax, len(starts)), np.nan)
    A = np.full((nmax, len(starts)), -200.0)
    Nz = np.full((nmax, len(starts)), -200.0)
    prev = partial_freq(np.arange(1, nmax + 1), f0, B)
    for j, s in enumerate(starts):
        X = np.abs(np.fft.rfft(x[s:s + N] * w, nfft)) * scale
        Xdb = common.db(X)
        for i in range(nmax):
            fp = prev[i]
            lo = int(max(1, (fp - search_frac * f0) / df))
            hi = int(min(len(X) - 2, (fp + search_frac * f0) / df))
            k = lo + int(np.argmax(Xdb[lo:hi + 1]))
            p, pk = _parabolic(Xdb, k)
            F[i, j] = (k + p) * df
            A[i, j] = pk
            kn = int(round((fp + 0.5 * f0) / df))
            Nz[i, j] = float(np.median(Xdb[max(0, kn - 2):kn + 3]))
            # follow the peak only when it is clearly above the noise
            if pk - Nz[i, j] > 12 and abs(F[i, j] - fp) < search_frac * f0:
                prev[i] = F[i, j]
    t = (starts + N / 2.0) / fs
    return {"t": t, "freq": F, "amp_db": A, "noise_db": Nz,
            "n": np.arange(1, nmax + 1), "win": N, "hop": hop}


# --------------------------------------------------------------------------
# Decay fitting
# --------------------------------------------------------------------------

def _robust_line(t, y, f_scale=1.0):
    A0 = np.polyfit(t, y, 1)
    res = optimize.least_squares(lambda p: p[0] * t + p[1] - y, A0,
                                 loss="soft_l1", f_scale=f_scale)
    return res.x  # slope, intercept


def _hinge_basis(t, tk):
    return np.vstack([np.ones_like(t), np.minimum(t, tk) - tk, np.maximum(t - tk, 0.0)]).T


def fit_decay(t: np.ndarray, level_db: np.ndarray, noise_db=None,
              margin_db: float = 10.0, min_points: int = 6,
              min_range_db: float = 8.0, t_end_max: float | None = None,
              two_stage_gain: float = 0.5, min_slope_ratio: float = 1.6) -> dict:
    """Fit the decay of a dB envelope.

    Fit region: from the envelope maximum to the first point where the level
    falls within ``margin_db`` of the noise reference (``noise_db`` may be an
    array per frame or a scalar; default: 10th percentile of the envelope).

    Returns single-slope T60 (robust soft-L1 line fit) and a two-stage fit
    (continuous hinge, knee chosen by grid search). The two-stage result is
    flagged ``two_stage=True`` only if it reduces the residual sum of squares
    to < ``two_stage_gain`` x the single-line fit, the first slope is at
    least ``min_slope_ratio`` times steeper than the second, the fast stage
    drops >= 6 dB, and the slow stage spans >= 30 % of the fit time and
    >= 6 dB (this rejects the bend where a decay meets the noise floor).
    Note: the fast-stage T60 is biased long when the fast stage lasts only a
    few analysis windows (window smoothing); the slow T60 and knee are robust.
    """
    out = {"t60": np.nan, "t60_fast": np.nan, "t60_slow": np.nan,
           "knee_s": np.nan, "knee_db": np.nan, "two_stage": False,
           "fit_start_s": np.nan, "fit_end_s": np.nan, "fit_range_db": np.nan,
           "resid_db_rms": np.nan, "peak_db": np.nan}
    t = np.asarray(t, float)
    y = np.asarray(level_db, float)
    if len(t) < min_points:
        return out
    if noise_db is None:
        noise = np.full_like(y, np.percentile(y, 10))
    else:
        nz = np.asarray(noise_db, float)
        if nz.ndim == 0:
            noise = np.full_like(y, float(nz))
        else:
            # The per-frame inter-harmonic level is dominated by window
            # leakage while the partial is loud, so it is NOT a noise floor.
            # Use its low percentile over the whole file instead: that is
            # where the gap level bottoms out (true noise / other sources).
            noise = np.full_like(y, np.percentile(nz, 5))
    i0 = int(np.argmax(y))
    out["peak_db"] = float(y[i0])
    below = np.nonzero(y[i0:] < noise[i0:] + margin_db)[0]
    i1 = i0 + (int(below[0]) if len(below) else len(y) - i0)
    if t_end_max is not None:
        i1 = min(i1, int(np.searchsorted(t, t_end_max)))
    if i1 - i0 < min_points:
        return out
    tt, yy = t[i0:i1], y[i0:i1]
    rng = float(yy.max() - yy.min())
    out.update(fit_start_s=float(tt[0]), fit_end_s=float(tt[-1]), fit_range_db=rng)
    if rng < min_range_db:
        return out
    slope, icpt = _robust_line(tt, yy)
    r1 = yy - (slope * tt + icpt)
    rss1 = float(np.sum(r1 ** 2))
    out["t60"] = -60.0 / slope if slope < 0 else np.inf
    out["resid_db_rms"] = float(np.sqrt(np.mean(r1 ** 2)))
    # two-stage hinge
    m = len(tt)
    if m >= 2 * min_points:
        best = (np.inf, None, None)
        for k in range(min_points // 2 + 1, m - min_points // 2 - 1):
            tk = tt[k]
            Ah = _hinge_basis(tt, tk)
            coef, *_ = np.linalg.lstsq(Ah, yy, rcond=None)
            rss = float(np.sum((Ah @ coef - yy) ** 2))
            if rss < best[0]:
                best = (rss, tk, coef)
        rss2, tk, coef = best
        if tk is not None:
            s1, s2 = coef[1], coef[2]
            yk = coef[0]
            slow_frac = (tt[-1] - tk) / (tt[-1] - tt[0])
            slow_range = yk - (coef[0] + s2 * (tt[-1] - tk))
            ok = (rss2 < two_stage_gain * rss1 and s1 < 0 and
                  (s2 >= 0 or s1 / s2 >= min_slope_ratio) and
                  yk < yy.max() - 6.0 and          # fast stage drops >= 6 dB
                  slow_frac >= 0.3 and             # knee not just the noise-floor bend
                  slow_range >= 6.0)               # slow stage itself is measurable
            if ok:
                out.update(two_stage=True, knee_s=float(tk),
                           knee_db=float(coef[0] - yy.max()),
                           t60_fast=float(-60.0 / s1),
                           t60_slow=float(-60.0 / s2) if s2 < 0 else np.inf)
    return out


def fit_t60_curve(freqs, t60s) -> dict:
    """Fit T60(f) = T0 / (1 + (f/fc)^p) in the log domain."""
    f = np.asarray(freqs, float)
    T = np.asarray(t60s, float)
    ok = np.isfinite(f) & np.isfinite(T) & (T > 0) & (T < 60)
    if ok.sum() < 3:
        return {"T0": np.nan, "fc": np.nan, "p": np.nan, "n": int(ok.sum())}
    f, T = f[ok], T[ok]

    def resid(q):
        T0, fc, p = np.exp(q[0]), np.exp(q[1]), q[2]
        return np.log(T0 / (1 + (f / fc) ** p)) - np.log(T)
    lo, hi = [-5, np.log(5), 0.3], [5, np.log(20000), 6]
    q0 = np.clip([np.log(T.max()), np.log(np.median(f)), 1.5],
                 np.array(lo) + 1e-6, np.array(hi) - 1e-6)
    r = optimize.least_squares(resid, q0, bounds=(lo, hi),
                               loss="soft_l1", f_scale=0.3)
    return {"T0": float(np.exp(r.x[0])), "fc": float(np.exp(r.x[1])), "p": float(r.x[2]),
            "n": int(ok.sum()), "resid_log_rms": float(np.sqrt(np.mean(r.fun ** 2)))}


# --------------------------------------------------------------------------
# One-call analysis
# --------------------------------------------------------------------------

def analyze_partials(x: np.ndarray, fs: int, f0_hint: float | None = None,
                     onset: float | None = None, n_partials: int = 16,
                     decay_partials=(1, 2, 3, 4, 6, 8, 12, 16)) -> dict:
    """Full partial analysis of one isolated note (times relative to onset)."""
    if onset is None:
        onset = simple_onset(x, fs)
    est = estimate_f0(x, fs, f0_hint=f0_hint, onset=onset)
    f0 = est["f0"]
    i0, i1 = (int(est["segment"][0] * fs), int(est["segment"][1] * fs))
    seg = x[i0:i1]
    pk = measure_peaks(seg, fs, f0, est["B_grid"], n_max=40, fcap=min(fs / 2 - 100, 6000))
    inh = {"f0": f0, "B": np.nan, "n_used": 0, "resid_cents_rms": np.nan}
    if len(pk["n"]) >= 4:
        inh = fit_inharmonicity(pk["n"], pk["freq"])
        if np.isfinite(inh["f0"]) and abs(common.cents(inh["f0"], f0)) < 60:
            # second pass with the fitted law (finds more partials)
            pk = measure_peaks(seg, fs, inh["f0"], max(inh["B"], 0.0), n_max=40,
                               search_frac=0.2, fcap=min(fs / 2 - 100, 6000))
            if len(pk["n"]) >= 4:
                inh = fit_inharmonicity(pk["n"], pk["freq"])
        else:
            inh = {"f0": f0, "B": np.nan, "n_used": 0, "resid_cents_rms": np.nan}
    f0_fit = inh["f0"] if np.isfinite(inh["f0"]) else f0
    B_fit = inh["B"] if np.isfinite(inh["B"]) else 0.0
    trk = track_partials(x, fs, f0_fit, max(B_fit, 0.0), n_partials=n_partials,
                         t_start=max(0.0, onset - 0.02))
    t_rel = trk["t"] - onset
    decays = {}
    for n in decay_partials:
        if n > len(trk["n"]):
            continue
        d = fit_decay(t_rel, trk["amp_db"][n - 1], trk["noise_db"][n - 1])
        d["freq"] = float(partial_freq(n, f0_fit, max(B_fit, 0.0)))
        decays[n] = d
    # all partials for the T60(f) curve
    all_t60 = []
    for n in trk["n"]:
        d = decays.get(int(n)) or fit_decay(t_rel, trk["amp_db"][n - 1], trk["noise_db"][n - 1])
        all_t60.append((partial_freq(n, f0_fit, max(B_fit, 0.0)), d["t60"]))
    curve = fit_t60_curve([a for a, _ in all_t60], [b for _, b in all_t60])
    # broadband envelope decay (2-stage)
    te, e = common.rms_envelope(x, fs, 0.05, 0.01)
    edb = common.db(e)
    bb = fit_decay(te - onset, edb, noise_db=np.percentile(edb, 3) + 0 * edb)
    # partial amplitudes at 100 ms after onset (spectral shape of the note)
    j100 = int(np.argmin(np.abs(t_rel - 0.1)))
    amps100 = trk["amp_db"][:, j100] - np.max(trk["amp_db"][:, j100])
    return {
        "onset_s": onset,
        "f0_estimate": est,
        "f0": f0_fit,
        "B": inh["B"],
        "inharmonicity": {k: v for k, v in inh.items() if k != "used"},
        "peaks": pk,
        "track": trk,
        "t_rel": t_rel,
        "decay": decays,
        "t60_curve": curve,
        "broadband_decay": bb,
        "partial_amps_100ms_db": amps100,
    }


def summary(res: dict) -> dict:
    """Small JSON-friendly subset of ``analyze_partials`` output."""
    return common.to_jsonable({
        "onset_s": res["onset_s"],
        "f0": res["f0"],
        "f0_coarse": res["f0_estimate"]["f0"],
        "B": res["B"],
        "inharmonicity": res["inharmonicity"],
        "n_peaks": len(res["peaks"]["n"]),
        "decay": {str(k): v for k, v in res["decay"].items()},
        "t60_curve": res["t60_curve"],
        "broadband_decay": res["broadband_decay"],
        "partial_amps_100ms_db": res["partial_amps_100ms_db"],
    })


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file")
    ap.add_argument("--f0", type=float, default=None, help="f0 hint in Hz")
    a = ap.parse_args(argv)
    x, fs = common.load_audio(a.file)
    json.dump(summary(analyze_partials(x, fs, a.f0)), sys.stdout, indent=1)
    print()


if __name__ == "__main__":
    main()

"""Attack / click analysis: onsets, click level, spectrum, duration, rattle.

Designed for pizzicato, slap-pull, snap (Bartok) pizz and hand-slap events
(RESEARCH.md §2.2-2.4). Main entry point: ``analyze_transient``.

Metrics (all times relative to the detected onset):

- ``click_dur_ms``: time from onset until the high-passed (> ``hp_hz``)
  envelope falls ``drop_db`` below its attack peak and stays there 10 ms.
- ``click_rel_db``: RMS of the high-passed signal over the click duration
  relative to the peak 50 ms RMS of the full-band note (dB). RESEARCH.md
  estimates -6 to -15 dB for a slap pull click.
- ``band_frac_db``: energy in ``click_band`` (default 2-10 kHz) over the
  first ``n_ms`` ms as a fraction of all energy in that window (dB).
- ``band_vs_sustain_db``: click-band power in the first ``n_ms`` vs. the
  click-band power 100-400 ms later (how much the attack sticks out of the
  note's own high harmonics).
- Spectral centroid trajectory (23 ms frames, 2.5 ms hop) and its values at
  fixed times; ``centroid_half_time_ms`` = time for the centroid to fall
  half-way from its attack maximum to its value at 500 ms.
- ``click_spectrum``: dB magnitude of the first ``n_ms`` vs. a same-length
  window of the sustain, in 1/6-octave bands; ``click_peak_hz`` = peak of
  the transient-minus-sustain spectrum above 1 kHz.
- Rattle periodicity: autocorrelation of the high-passed envelope over the
  click region; ``rattle_period_ratio`` = best lag / note period (1.0 means
  the clicks repeat at the string period, i.e. the click is *pitched*),
  ``rattle_acf`` its normalised strength, ``n_rebounds`` = envelope peaks
  within 20 dB of the first one, spaced >= 0.5 periods apart.

CLI: ``python transients.py file.wav [--f0 55]``.
"""
from __future__ import annotations

import argparse
import json
import sys

import numpy as np
from scipy import signal

try:
    from . import common
except ImportError:  # run as a script
    import common  # type: ignore


# --------------------------------------------------------------------------
# Onsets
# --------------------------------------------------------------------------

def detect_onset(x: np.ndarray, fs: int, thresh_db: float = -30.0,
                 floor_margin_db: float = 6.0) -> float:
    """Onset of an isolated note (s).

    1. 2 ms RMS envelope of the pre-emphasised signal (emphasises the attack);
    2. first frame above (global peak + ``thresh_db``);
    3. walk back to where the envelope is within ``floor_margin_db`` of the
       pre-onset noise floor (so the onset marks the very start of the attack).
    """
    y = np.diff(x, prepend=x[0])
    t, e = common.rms_envelope(y, fs, 0.002, 0.00025)
    edb = common.db(e)
    k = int(np.argmax(edb > edb.max() + thresh_db))
    floor = np.percentile(edb[:k], 20) if k > 20 else edb.max() - 90.0
    j = k
    while j > 0 and edb[j - 1] > floor + floor_margin_db:
        j -= 1
    return float(max(0.0, t[j] - 0.001))


def detect_onsets(x: np.ndarray, fs: int, min_gap_s: float = 0.08,
                  delta_db: float = 9.0) -> list[float]:
    """Onsets in a phrase: peaks of a log-energy novelty function (10 ms
    frames, 2.5 ms hop, pre-emphasised signal) that rise ``delta_db`` above
    the minimum of the previous 50 ms and exceed peak-40 dB; each is refined
    with ``detect_onset``."""
    y = np.diff(x, prepend=x[0])  # pre-emphasis: attacks are broadband
    t, e = common.rms_envelope(y, fs, 0.01, 0.0025)
    edb = common.db(e)
    lag = int(0.05 / 0.0025)
    rise = edb - ndi_min(edb, lag)
    cand, _ = signal.find_peaks(rise, height=delta_db, distance=int(min_gap_s / 0.0025))
    cand = [c for c in cand if edb[c] > edb.max() - 40]
    out = []
    for c in cand:
        a = max(0, int((t[c] - 0.03) * fs))
        b = min(len(x), int((t[c] + 0.03) * fs))
        o = a / fs + detect_onset(x[a:b], fs, thresh_db=-20)
        if not out or o - out[-1] >= min_gap_s:
            out.append(o)
    return out


def ndi_min(v: np.ndarray, lag: int) -> np.ndarray:
    """Running minimum of v over the current and previous ``lag`` samples."""
    vp = np.concatenate([np.full(lag, v[0]), v])
    win = np.lib.stride_tricks.sliding_window_view(vp, lag + 1)
    return win.min(axis=1)


# --------------------------------------------------------------------------
# Transient metrics
# --------------------------------------------------------------------------

def spectral_centroid(x: np.ndarray, fs: int, onset: float, t_max: float = 0.8,
                      nwin: int = 1024, hop_s: float = 0.0025,
                      fmin: float = 20.0) -> tuple[np.ndarray, np.ndarray]:
    hop = max(1, int(hop_s * fs))
    w = np.hanning(nwin)
    f = np.fft.rfftfreq(nwin, 1 / fs)
    band = f >= fmin
    starts = np.arange(max(0, int(onset * fs) - nwin // 2),
                       min(len(x) - nwin, int((onset + t_max) * fs)), hop)
    cen = np.full(len(starts), np.nan)
    for i, s in enumerate(starts):
        X = np.abs(np.fft.rfft(x[s:s + nwin] * w))[band]
        if X.sum() > 0:
            cen[i] = float(np.sum(f[band] * X) / X.sum())
    return (starts + nwin / 2) / fs - onset, cen


def band_spectrum_db(seg: np.ndarray, fs: int, frac: int = 6,
                     fmin: float = 50.0, fmax: float = 16000.0):
    """Fractional-octave band levels (dB, power sum) of one segment."""
    w = signal.windows.tukey(len(seg), 0.2)
    nfft = int(2 ** np.ceil(np.log2(max(len(seg), 4096))))
    P = np.abs(np.fft.rfft(seg * w, nfft)) ** 2
    f = np.fft.rfftfreq(nfft, 1 / fs)
    k = np.arange(np.ceil(frac * np.log2(fmin / 1000)), np.floor(frac * np.log2(fmax / 1000)) + 1)
    fc = 1000 * 2 ** (k / frac)
    lv = np.empty(len(fc))
    for i, c in enumerate(fc):
        m = (f >= c * 2 ** (-0.5 / frac)) & (f < c * 2 ** (0.5 / frac))
        lv[i] = 10 * np.log10(P[m].sum() + 1e-30) if m.any() else np.nan
    return fc, lv


def analyze_transient(x: np.ndarray, fs: int, onset: float | None = None,
                      f0: float | None = None, n_ms: float = 30.0,
                      hp_hz: float = 2000.0, click_band=(2000.0, 10000.0),
                      drop_db: float = 20.0) -> dict:
    if onset is None:
        onset = detect_onset(x, fs)
    i_on = int(onset * fs)
    nyq = fs / 2
    hp_sos = signal.butter(4, min(hp_hz, 0.45 * fs), btype="high", fs=fs, output="sos")
    hp = signal.sosfiltfilt(hp_sos, x)
    t_e, e_hp = common.rms_envelope(hp, fs, 0.001, 0.00025)
    t_e = t_e - onset
    edb = common.db(e_hp)
    att = (t_e >= -0.005) & (t_e <= 0.05)
    k_pk = int(np.nonzero(att)[0][np.argmax(edb[att])])
    pk_db = edb[k_pk]
    # duration: first time after the peak that the envelope stays > drop_db
    # down for 10 ms, or 1.2 string periods if f0 is known (so the gaps
    # between rattle rebounds do not end the click early)
    hold = int(max(0.010, 1.2 / f0 if f0 else 0.0) / 0.00025)
    below = edb < pk_db - drop_db
    k_end = len(edb) - 1
    for k in range(k_pk, len(edb) - hold):
        if below[k] and below[k:k + hold].all():
            k_end = k
            break
    click_dur = max(0.0005, float(t_e[k_end]))
    # level relative to note peak
    t_n, e_n = common.rms_envelope(x, fs, 0.05, 0.005)
    note_peak_rms = float(e_n.max())
    c_seg = hp[i_on:i_on + max(1, int(click_dur * fs))]
    click_rms = float(np.sqrt(np.mean(c_seg ** 2))) if len(c_seg) else 0.0
    click_rel_db = 20 * np.log10(max(click_rms, 1e-12) / max(note_peak_rms, 1e-12))
    # band energy in the first n_ms
    n = int(n_ms * 1e-3 * fs)
    seg = x[i_on:i_on + n]
    hi = min(click_band[1], 0.49 * fs)
    bp = signal.butter(4, [click_band[0], hi], btype="band", fs=fs, output="sos")
    xb = signal.sosfiltfilt(bp, x)
    e_band = float(np.sum(xb[i_on:i_on + n] ** 2))
    e_all = float(np.sum(seg ** 2)) + 1e-30
    s0 = i_on + int(0.1 * fs)
    s1 = min(len(x), i_on + int(0.4 * fs))
    sus_band_pow = float(np.mean(xb[s0:s1] ** 2)) if s1 > s0 else np.nan
    band_vs_sustain = 10 * np.log10((e_band / max(n, 1)) / (sus_band_pow + 1e-30)) if np.isfinite(sus_band_pow) else np.nan
    # spectral centroid trajectory
    t_c, cen = spectral_centroid(x, fs, onset)

    def cen_at(tq):
        j = np.argmin(np.abs(t_c - tq))
        return float(cen[j]) if len(cen) and abs(t_c[j] - tq) < 0.01 else np.nan
    c_att = float(np.nanmax(cen[(t_c >= 0) & (t_c <= 0.03)])) if np.any((t_c >= 0) & (t_c <= 0.03)) else np.nan
    c_500 = cen_at(0.5) if np.isfinite(cen_at(0.5)) else float(np.nanmedian(cen[-10:])) if len(cen) else np.nan
    half = np.nan
    if np.isfinite(c_att) and np.isfinite(c_500) and c_att > c_500:
        target = c_500 + 0.5 * (c_att - c_500)
        after = np.nonzero((t_c > 0) & (cen < target))[0]
        if len(after):
            half = float(t_c[after[0]] * 1e3)
    # click spectrum vs sustain (1/6 octave)
    pre = int(0.002 * fs)
    tr_seg = x[max(0, i_on - pre):i_on + n]
    su_seg = x[s0:s0 + len(tr_seg)] if s0 + len(tr_seg) <= len(x) else x[-len(tr_seg):]
    fc, lv_t = band_spectrum_db(tr_seg, fs)
    _, lv_s = band_spectrum_db(su_seg, fs)
    diff = lv_t - lv_s
    m1k = (fc >= 1000) & (fc <= min(12000, 0.45 * fs)) & np.isfinite(diff)
    click_peak_hz = float(fc[m1k][np.argmax(diff[m1k])]) if m1k.any() else np.nan
    lv_t_rel = lv_t - np.nanmax(lv_t)
    m_hi = (fc >= 1000) & (fc <= min(12000, 0.45 * fs)) & np.isfinite(lv_t_rel)
    click_abs_peak_hz = float(fc[m_hi][np.argmax(lv_t_rel[m_hi])]) if m_hi.any() else np.nan
    # rattle periodicity
    rat = {"rattle_lag_ms": np.nan, "rattle_period_ratio": np.nan, "rattle_acf": np.nan,
           "n_rebounds": 0}
    if f0:
        T = 1.0 / f0
        span = max(click_dur, 2.5 * T)
        span = min(span, 6 * T, 0.25)
        a = (t_e >= 0) & (t_e <= span)
        env = e_hp[a]
        if len(env) > 20:
            v = env - env.mean()
            ac = np.correlate(v, v, mode="full")[len(v) - 1:]
            ac = ac / (ac[0] + 1e-30)
            dt = 0.00025
            lags = np.arange(len(ac)) * dt
            # highest *local maximum* of the ACF between 0.4 T and 2.2 T (the
            # ACF of a smooth envelope is largest at small lags, so a plain
            # argmax would just return the lower search bound)
            pks, _ = signal.find_peaks(ac)
            lo, hi = 0.4 * T, min(2.2 * T, lags[-1] * 0.8)
            pks = [p for p in pks if lo <= lags[p] <= hi]
            if pks:
                j = max(pks, key=lambda p: ac[p])
                rat.update(rattle_lag_ms=float(lags[j] * 1e3),
                           rattle_period_ratio=float(lags[j] / T),
                           rattle_acf=float(ac[j]))
            pk, _ = signal.find_peaks(common.db(env), height=pk_db - drop_db,
                                      distance=max(1, int(0.5 * T / 0.00025)))
            rat["n_rebounds"] = int(len(pk))
    return {
        "onset_s": onset,
        "hp_peak_db": float(pk_db),
        "hp_peak_t_ms": float(t_e[k_pk] * 1e3),
        "click_dur_ms": click_dur * 1e3,
        "click_rel_db": float(click_rel_db),
        "band_frac_db": float(10 * np.log10(e_band / e_all + 1e-30)),
        "band_vs_sustain_db": float(band_vs_sustain),
        "centroid_attack_hz": c_att,
        "centroid_50ms_hz": cen_at(0.05),
        "centroid_100ms_hz": cen_at(0.1),
        "centroid_300ms_hz": cen_at(0.3),
        "centroid_500ms_hz": c_500,
        "centroid_half_time_ms": half,
        "click_peak_hz": click_peak_hz,
        "click_abs_peak_hz": click_abs_peak_hz,
        **rat,
        # arrays for plots
        "_t_env": t_e, "_hp_env_db": edb, "_t_centroid": t_c, "_centroid": cen,
        "_spec_fc": fc, "_spec_transient_db": lv_t, "_spec_sustain_db": lv_s,
    }


def summary(res: dict) -> dict:
    return common.to_jsonable({k: v for k, v in res.items() if not k.startswith("_")})


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("file")
    ap.add_argument("--f0", type=float, default=None)
    a = ap.parse_args(argv)
    x, fs = common.load_audio(a.file)
    json.dump(summary(analyze_transient(x, fs, f0=a.f0)), sys.stdout, indent=1)
    print()


if __name__ == "__main__":
    main()

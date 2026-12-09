"""Long-term average spectrum (LTAS) in fractional-octave bands + comparison.

``ltas`` returns band levels (dB, power-summed Welch PSD) on base-2
fractional-octave centres fc = 1000 * 2^(k/frac) (frac = 3 -> 1/3 octave,
6 -> 1/6 octave). Silent frames (below peak - ``gate_db``) are excluded so
long tails or leading silence do not tilt the spectrum.

``compare_ltas`` level-aligns two LTAS over [fmin, fmax] (removes the mean
difference) and reports per-band differences, the RMS deviation and the max
absolute deviation - the Phase 4 acceptance metric (within +/-3 dB from
40 Hz to 5 kHz, PLAN.md).

``average_ltas`` power-averages several LTAS (each normalised first).

CLI: ``python ltas.py a.wav [b.wav]`` prints the LTAS (and comparison).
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


def band_centres(frac: int = 3, fmin: float = 20.0, fmax: float = 20000.0) -> np.ndarray:
    k = np.arange(np.ceil(frac * np.log2(fmin / 1000)), np.floor(frac * np.log2(fmax / 1000)) + 1)
    return 1000.0 * 2.0 ** (k / frac)


def _gate(x: np.ndarray, fs: int, gate_db: float, frame_s: float = 0.05) -> np.ndarray:
    if gate_db is None:
        return x
    n = int(frame_s * fs)
    if len(x) < 2 * n:
        return x
    m = len(x) // n
    fr = x[:m * n].reshape(m, n)
    lv = common.db(np.sqrt(np.mean(fr ** 2, axis=1)))
    keep = lv > lv.max() - gate_db
    return fr[keep].ravel()


def ltas(x: np.ndarray, fs: int, frac: int = 3, fmin: float = 20.0,
         fmax: float = 20000.0, nfft: int = 16384, gate_db: float | None = 60.0,
         normalize: str | None = "max") -> dict:
    """Band levels (dB). normalize: None, 'max' (peak band = 0 dB) or
    'total' (total power in 40 Hz-5 kHz = 0 dB)."""
    y = _gate(x, fs, gate_db)
    nper = min(nfft, len(y))
    f, P = signal.welch(y, fs, window="hann", nperseg=nper, noverlap=nper // 2,
                        nfft=max(nfft, nper), scaling="spectrum")
    fmax = min(fmax, fs / 2 * 0.98)
    fc = band_centres(frac, fmin, fmax)
    lv = np.full(len(fc), np.nan)
    df = f[1] - f[0]
    for i, c in enumerate(fc):
        lo, hi = c * 2 ** (-0.5 / frac), c * 2 ** (0.5 / frac)
        m = (f >= lo) & (f < hi)
        if m.sum() == 0:  # band narrower than a bin: interpolate the PSD
            p = np.interp(c, f, P) * (hi - lo) / df
        else:
            p = P[m].sum()
        lv[i] = 10 * np.log10(p + 1e-30)
    if normalize == "max":
        lv -= np.nanmax(lv)
    elif normalize == "total":
        m = (fc >= 40) & (fc <= 5000)
        lv -= 10 * np.log10(np.nansum(10 ** (lv[m] / 10)))
    return {"fc": fc, "level_db": lv, "frac": frac}


def compare_ltas(a: dict, b: dict, fmin: float = 40.0, fmax: float = 5000.0,
                 align: bool = True) -> dict:
    """Difference a - b (dB) per band over [fmin, fmax]. With ``align``
    the mean difference (overall gain) is removed first."""
    if a["frac"] != b["frac"]:
        raise ValueError("LTAS band resolutions differ")
    fc = a["fc"]
    lb = np.interp(np.log(fc), np.log(b["fc"]), b["level_db"], left=np.nan, right=np.nan)
    m = (fc >= fmin) & (fc <= fmax) & np.isfinite(a["level_db"]) & np.isfinite(lb)
    d = a["level_db"][m] - lb[m]
    offset = float(np.mean(d)) if align else 0.0
    d = d - offset
    return {"fc": fc[m], "diff_db": d, "offset_db": offset,
            "rms_db": float(np.sqrt(np.mean(d ** 2))), "max_abs_db": float(np.max(np.abs(d))),
            "within_3db": bool(np.all(np.abs(d) <= 3.0))}


def average_ltas(items: list[dict]) -> dict:
    """Power-average several LTAS of the same band set (each normalised to its
    40 Hz-5 kHz total first so loud files do not dominate)."""
    if not items:
        raise ValueError("no LTAS to average")
    fc = items[0]["fc"]
    acc = []
    for it in items:
        lv = np.asarray(it["level_db"], float)
        m = (fc >= 40) & (fc <= 5000)
        lv = lv - 10 * np.log10(np.nansum(10 ** (lv[m] / 10)))
        acc.append(10 ** (lv / 10))
    mean = 10 * np.log10(np.nanmean(acc, axis=0))
    return {"fc": fc, "level_db": mean - np.nanmax(mean), "frac": items[0]["frac"],
            "n": len(items),
            "spread_db": np.nanstd(10 * np.log10(np.array(acc)), axis=0)}


def shape_summary(l: dict) -> dict:
    """A few scalar descriptors of an LTAS (for tables): peak band, -10 dB
    upper edge, and the level of standard regions relative to the peak."""
    fc, lv = np.asarray(l["fc"]), np.asarray(l["level_db"])
    lv = lv - np.nanmax(lv)
    pk = float(fc[np.nanargmax(lv)])

    def region(lo, hi):
        m = (fc >= lo) & (fc < hi)
        return float(10 * np.log10(np.nanmean(10 ** (lv[m] / 10)))) if m.any() else np.nan
    above = np.nonzero((fc > pk) & (lv < -20))[0]
    edge20 = float(fc[above[0]]) if len(above) else np.nan
    above = np.nonzero((fc > pk) & (lv < -10))[0]
    edge10 = float(fc[above[0]]) if len(above) else np.nan
    return {"peak_hz": pk, "upper_edge_-10db_hz": edge10, "upper_edge_-20db_hz": edge20,
            "lvl_30_60": region(30, 60), "lvl_60_250": region(60, 250),
            "lvl_250_1k": region(250, 1000), "lvl_1k_5k": region(1000, 5000),
            "lvl_5k_10k": region(5000, 10000)}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="+")
    ap.add_argument("--frac", type=int, default=3)
    a = ap.parse_args(argv)
    ls = []
    for p in a.files[:2]:
        x, fs = common.load_audio(p)
        ls.append(ltas(x, fs, frac=a.frac))
    out = {"ltas": [{"fc": l["fc"], "level_db": l["level_db"]} for l in ls],
           "shape": [shape_summary(l) for l in ls]}
    if len(ls) == 2:
        c = compare_ltas(ls[0], ls[1])
        out["compare"] = c
    json.dump(common.to_jsonable(out), sys.stdout, indent=1)
    print()


if __name__ == "__main__":
    main()

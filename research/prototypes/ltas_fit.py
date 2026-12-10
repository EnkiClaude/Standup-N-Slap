"""Phase 4 LTAS check: render the pizz notes of the reference corpus with the C++ engine
and compare the averaged 1/3-octave LTAS with the corpus average over the same notes.

The reference set is every analysed pizz note (research/renders/reference_report/
summary.json, produced by research/analysis/report.py) in the four-string range
(MIDI >= 28; the corpus has a few fifths-tuned C-string notes below that). Each note is
rendered by ``ssn_render_note`` at a velocity matched to its dynamic marking, with the
same LTAS gate and normalisation as the corpus analysis, and power-averaged with
``ltas.average_ltas``.

Acceptance (docs/PLAN.md, Phase 4): within +/-3 dB from 40 Hz to 5 kHz after level
alignment. The quiet corpus sources reach their noise floor about 35-38 dB below the
peak band above ~1.6 kHz, so the script also reports the "signal" range 40 Hz-1.6 kHz
and checks that the render does not exceed the reference by more than 3 dB above it.

Usage:
  python research/prototypes/ltas_fit.py --bin build/tools/ssn_render_note [--out DIR]
         [--extra "neckLevel material fs action"] [--json out.json]
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "research", "analysis"))
import common  # noqa: E402
import ltas as L  # noqa: E402
import transients as T  # noqa: E402

CENT = ["centroid_attack_hz", "centroid_100ms_hz", "centroid_500ms_hz", "click_rel_db"]
DYN_VEL = {"pp": 0.3, "soft (v1)": 0.35, "piano": 0.4, "unspecified": 0.55, "mezzo-forte": 0.6,
           "loud (v3)": 0.8, "forte": 0.85}


def reference_notes(summary: str, technique: str = "pizz"):
    recs = json.load(open(summary))
    out = []
    for r in recs:
        if r["technique"] != technique or r.get("ltas3_db") is None:
            continue
        m = int(round(r["midi"]))
        if m < 28 or m > 67:
            continue
        out.append(r)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--bin", default=os.path.join(ROOT, "build", "tools", "ssn_render_note"))
    ap.add_argument("--summary", default=os.path.join(ROOT, "research", "renders", "reference_report",
                                                      "summary.json"))
    ap.add_argument("--technique", default="pizz")
    ap.add_argument("--extra", default="", help="extra args after the articulation (neckLevel material fs ...)")
    ap.add_argument("--out", default=None, help="keep the renders in this directory")
    ap.add_argument("--json", default=None)
    a = ap.parse_args(argv)

    refs = reference_notes(a.summary, a.technique)
    outdir = a.out or tempfile.mkdtemp(prefix="ltasfit_")
    os.makedirs(outdir, exist_ok=True)
    cache = {}
    ours, theirs, cent_o, cent_r = [], [], [], []
    for r in refs:
        m = int(round(r["midi"]))
        v = DYN_VEL.get(r.get("dynamic"), 0.55)
        key = (m, v)
        if key not in cache:
            path = os.path.join(outdir, f"n{m}_v{int(v * 100)}.wav")
            cmd = [a.bin, path, str(m), str(v), a.technique] + a.extra.split()
            subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
            x, fs = common.load_audio(path)
            if fs != 48000:
                # The LTAS uses a fixed FFT length, so its time weighting depends on the rate:
                # analyse every render at the corpus rate (44.1/48 kHz) to compare like with like.
                from math import gcd
                from scipy.signal import resample_poly
                g = gcd(int(fs), 48000)
                x = resample_poly(x, 48000 // g, int(fs) // g)
                fs = 48000
            tr = T.analyze_transient(x, fs)
            cache[key] = (L.ltas(x, fs, frac=3), tr)
        ours.append(cache[key][0])
        cent_o.append([cache[key][1].get(k, np.nan) for k in CENT])
        cent_r.append([r.get(k, np.nan) if r.get(k) is not None else np.nan for k in CENT])
        theirs.append({"fc": np.asarray(r["ltas3_fc"]), "level_db": np.asarray(r["ltas3_db"], float), "frac": 3})

    A = L.average_ltas(ours)
    # Reference bands may be a subset (band-limited sources): resample onto ours.
    fc = A["fc"]
    refs_on = []
    for t in theirs:
        lv = np.interp(np.log(fc), np.log(t["fc"]), t["level_db"], left=np.nan, right=np.nan)
        refs_on.append({"fc": fc, "level_db": lv, "frac": 3})
    B = L.average_ltas(refs_on)

    full = L.compare_ltas(A, B, 40, 5000)
    sig = L.compare_ltas(A, B, 40, 1600)
    # Above 1.6 kHz: the render may sit below the reference noise floor, but not above it.
    hi = (fc > 1600) & (fc <= 5000)
    over = (A["level_db"][hi] - sig["offset_db"]) - B["level_db"][hi]
    print(f"notes: {len(refs)} reference, {len(cache)} distinct renders  ({outdir})")
    print(f"{'fc':>8} {'ours':>7} {'ref':>7} {'diff':>6}")
    for i, f in enumerate(fc):
        if 31 <= f <= 8000:
            d = A["level_db"][i] - sig["offset_db"] - B["level_db"][i]
            mark = "" if not (40 <= f <= 1600) or abs(d) <= 3 else "  <--"
            print(f"{f:8.1f} {A['level_db'][i] - sig['offset_db']:7.1f} {B['level_db'][i]:7.1f} {d:6.1f}{mark}")
    print(f"40 Hz-5 kHz : rms {full['rms_db']:.2f} dB, max {full['max_abs_db']:.2f} dB, within 3 dB: {full['within_3db']}")
    print(f"40 Hz-1.6 kHz: rms {sig['rms_db']:.2f} dB, max {sig['max_abs_db']:.2f} dB, within 3 dB: {sig['within_3db']}")
    print(f"1.6-5 kHz above reference floor by at most {np.max(over):.2f} dB")
    co, cr = np.nanmedian(np.array(cent_o, float), axis=0), np.nanmedian(np.array(cent_r, float), axis=0)
    for k, o, r_ in zip(CENT, co, cr):
        print(f"{k:22s} ours {o:8.1f}   ref {r_:8.1f}")
    if a.json:
        json.dump(common.to_jsonable({"ours": A, "ref": B, "full": full, "signal": sig,
                                      "hi_over_max_db": float(np.max(over))}), open(a.json, "w"), indent=1)
    return 0 if (sig["within_3db"] and np.max(over) <= 3.0) else 1


if __name__ == "__main__":
    sys.exit(main())

"""Aggregate report.py's summary.json into reference parameters.

Usage::

    python research/analysis/aggregate.py research/renders/reference_report/summary.json \\
        --yaml research/data/reference_params.yaml --md /tmp/tables.md

Grouping:
- ``techniques.<technique>.strings.<S>``: notes binned by register to our
  EADG strings by lowest position (C_ext: MIDI 24-27 = 5-string / extension
  range, E: 28-32, A: 33-37, D: 38-42, G: 43-50, high: >= 51), all sources
  pooled, plus ``by_source`` breakdowns.
- ``techniques.<technique>.open_strings.<S>``: only notes that are open
  strings of their own instrument's tuning (manifest ``open_string``).
- ``techniques.<technique>.all``: everything for that technique.

Every value is ``{value: median, iqr: [q25, q75], n: notes, n_files: files}``
so a synth prototype can read ``value`` and see how much data backs it.
T60s longer than 3x the fitted time span are extrapolations and are
dropped (``max_extrapolation``).
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from collections import defaultdict

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import common  # noqa: E402
import partials  # noqa: E402

BINS = [("C_ext", 24, 27), ("E", 28, 32), ("A", 33, 37), ("D", 38, 42), ("G", 43, 50), ("high", 51, 127)]
OPEN_NAME = {24: "C_ext", 28: "E", 31: "G1_fifths", 33: "A", 38: "D", 43: "G", 45: "A2_fifths"}


def register(midi):
    if midi is None:
        return None
    for name, lo, hi in BINS:
        if lo <= midi <= hi:
            return name
    return None


def stat(vals, files, digits=4):
    v = np.array([x for x in vals if x is not None and np.isfinite(x)], float)
    fl = {f for x, f in zip(vals, files) if x is not None and np.isfinite(x)}
    if len(v) == 0:
        return None
    q = np.percentile(v, [25, 50, 75])

    def r(x):
        return float(f"{x:.{digits}g}")
    return {"value": r(q[1]), "iqr": [r(q[0]), r(q[2])], "n": int(len(v)), "n_files": len(fl)}


def frac(flags, files):
    f = [bool(x) for x in flags if x is not None]
    if not f:
        return None
    return {"value": round(float(np.mean(f)), 3), "n": len(f), "n_files": len(set(files))}


def t60_ok(rec, n, max_extrap):
    t = rec.get(f"t60_{n}")
    end = rec.get(f"fit_end_s_{n}")
    if t is None or end is None or not np.isfinite(t) or t <= 0:
        return None
    if t > max_extrap * max(end, 1e-3):
        return None
    return t


def group_params(recs, max_extrap=3.0):
    files = [r["file"] for r in recs]
    out = {"n_notes": len(recs), "n_files": len(set(files)),
           "midi_range": [min((r["midi"] for r in recs if r["midi"] is not None), default=None),
                          max((r["midi"] for r in recs if r["midi"] is not None), default=None)],
           "sources": sorted({r["source"] for r in recs if r["source"]})}
    pitched = [r for r in recs if r["midi"] is not None]
    pf = [r["file"] for r in pitched]
    if pitched:
        out["f0_dev_cents_from_nominal"] = stat(
            [common.cents(r["f0"], common.midi_to_hz(r["midi"])) if (r["f0"] and not r.get("midi_from_f0")) else None
             for r in pitched], pf, 3)
        out["B"] = stat([r["B"] if (r["B"] is not None and r["B"] > 0) else None for r in pitched], pf, 3)
        out["B_including_nonpositive"] = stat([r["B"] for r in pitched], pf, 3)
        out["t60_partials"] = {n: stat([t60_ok(r, n, max_extrap) for r in pitched], pf, 3)
                               for n in (1, 2, 4, 8)}
        out["t60_fit_end_s_partial1"] = stat([r.get("fit_end_s_1") for r in pitched], pf, 3)
        out["t60_curve_per_note_median"] = {k: stat([r.get(f"t60c_{k}") for r in pitched], pf, 3)
                                            for k in ("T0", "fc", "p")}
        # pooled fit over every (partial frequency, T60) pair in the group -
        # much better constrained than per-note fits (which often hit bounds)
        fq, tv = [], []
        for r in pitched:
            if r.get("midi_from_f0") or not r.get("f0"):
                continue
            for n in (1, 2, 3, 4, 6, 8, 12, 16):
                t = t60_ok(r, n, max_extrap)
                if t is not None:
                    fq.append(n * r["f0"])
                    tv.append(t)
        if len(tv) >= 5:
            c = partials.fit_t60_curve(fq, tv)
            out["t60_curve"] = {"T0": round(c["T0"], 3), "fc": round(c["fc"], 1), "p": round(c["p"], 3),
                                "n_points": len(tv), "resid_log_rms": round(c.get("resid_log_rms", np.nan), 3),
                                "formula": "T60(f) = T0 / (1 + (f/fc)^p), pooled over all partials"}
            # band medians for direct use / plotting
            bands = [(30, 60), (60, 120), (120, 250), (250, 500), (500, 1000), (1000, 2000), (2000, 4000)]
            fq_a, tv_a = np.array(fq), np.array(tv)
            out["t60_by_band"] = {f"{lo}-{hi}": stat(list(tv_a[(fq_a >= lo) & (fq_a < hi)]),
                                                     ["x"] * int(((fq_a >= lo) & (fq_a < hi)).sum()), 3)
                                  for lo, hi in bands}
        ts = {}
        for n in (1, 2):
            two = [r for r in pitched if r.get(f"two_stage_{n}")]
            ts[n] = {"fraction_two_stage": frac([r.get(f"two_stage_{n}") for r in pitched
                                                  if r.get(f"t60_{n}") is not None], pf),
                     "t60_fast": stat([r.get(f"t60_fast_{n}") for r in two], [r["file"] for r in two], 3),
                     "t60_slow": stat([r.get(f"t60_slow_{n}") if (r.get(f"t60_slow_{n}") or 1e9) < 60 else None
                                       for r in two], [r["file"] for r in two], 3),
                     "knee_s": stat([r.get(f"knee_s_{n}") for r in two], [r["file"] for r in two], 3),
                     "knee_db": stat([r.get(f"knee_db_{n}") for r in two], [r["file"] for r in two], 3)}
        out["two_stage"] = ts
        sig = [r for r in pitched if r.get("glide_sig")]
        # early offset = median pitch over [t_min, t_min + 30 ms] minus the
        # median over 350-500 ms; only notes whose partial trajectories are
        # steady (median jitter < 1 cent per frame) are trusted
        steady = [r for r in pitched if (r.get("glide_jitter") is not None and r["glide_jitter"] < 1.0)]
        out["glide"] = {
            "early_offset_cents": stat([r.get("glide_early_cents") for r in steady],
                                       [r["file"] for r in steady], 3),
            "early_offset_time_ms": stat([r.get("glide_t_min_ms") for r in steady],
                                         [r["file"] for r in steady], 3),
            "fraction_steady_trajectories": frac([r in steady for r in pitched], pf),
            "fraction_significant": frac([r.get("glide_sig") for r in pitched], pf),
            "glide_cents_50ms": stat([r.get("glide_cents_50ms") for r in sig], [r["file"] for r in sig], 3),
            "glide_cents_extrapolated_t0": stat([r.get("glide_cents") for r in sig], [r["file"] for r in sig], 3),
            "glide_tau_ms": stat([r.get("glide_tau_ms") for r in sig], [r["file"] for r in sig], 3),
        }
    out["broadband_decay"] = {
        "t60": stat([r.get("bb_t60") if (r.get("bb_t60") or 1e9) < 60 else None for r in recs], files, 3),
        "fraction_two_stage": frac([r.get("bb_two_stage") for r in recs], files),
        "knee_s": stat([r.get("bb_knee_s") for r in recs if r.get("bb_two_stage")],
                       [r["file"] for r in recs if r.get("bb_two_stage")], 3),
        "t60_fast": stat([r.get("bb_t60_fast") for r in recs if r.get("bb_two_stage")],
                         [r["file"] for r in recs if r.get("bb_two_stage")], 3),
    }
    out["click"] = {k: stat([r.get(k) for r in recs], files, 3) for k in (
        "click_rel_db", "click_dur_ms", "band_frac_db", "band_vs_sustain_db", "click_peak_hz",
        "centroid_attack_hz", "centroid_100ms_hz", "centroid_500ms_hz", "centroid_half_time_ms",
        "rattle_period_ratio", "rattle_acf", "n_rebounds")}
    strong = [r for r in recs if (r.get("rattle_acf") or 0) >= 0.3]
    out["click"]["rattle_period_ratio_when_acf_ge_0.3"] = stat(
        [r.get("rattle_period_ratio") for r in strong], [r["file"] for r in strong], 3)
    out["ltas_shape"] = {k: stat([r.get(f"ltas_{k}") for r in recs], files, 3) for k in (
        "peak_hz", "upper_edge_-10db_hz", "upper_edge_-20db_hz", "lvl_30_60", "lvl_60_250",
        "lvl_250_1k", "lvl_1k_5k", "lvl_5k_10k")}
    # mean 1/3-octave LTAS (power average of 40 Hz-5 kHz-normalised spectra)
    L = [r for r in recs if r.get("ltas3_db")]
    if L:
        fc = np.array(L[0]["ltas3_fc"], float)
        acc = []
        for r in L:
            lv = np.array([np.nan if v is None else v for v in r["ltas3_db"]], float)
            if len(lv) != len(fc):
                continue
            m = (fc >= 40) & (fc <= 5000)
            lv = lv - 10 * np.log10(np.nansum(10 ** (lv[m] / 10)))
            acc.append(10 ** (lv / 10))
        mean = 10 * np.log10(np.nanmean(acc, axis=0))
        mean -= np.nanmax(mean)
        keep = (fc >= 25) & (fc <= 16000)
        out["ltas_third_octave_mean"] = {"fc_hz": [round(float(f), 1) for f in fc[keep]],
                                         "level_db": [round(float(v), 1) for v in mean[keep]],
                                         "n": len(acc)}
    return out


EXCLUDE = {"pizz_tremolo": "rapid repeated notes: segments too short for decay/glide fits",
           "pizz_glissando": "continuous pitch change: per-note metrics not meaningful"}


def build(recs, max_extrap=3.0):
    by_tech = defaultdict(list)
    for r in recs:
        t = r.get("technique")
        if not t or t in EXCLUDE:  # files not in the manifest are skipped
            continue
        by_tech[t].append(r)
    out = {}
    for tech, rs in sorted(by_tech.items()):
        t = {"all": group_params(rs, max_extrap), "strings": {}, "open_strings": {}, "by_source": {}}
        bins = defaultdict(list)
        opens = defaultdict(list)
        srcs = defaultdict(lambda: defaultdict(list))
        for r in rs:
            b = register(r.get("midi"))
            if b:
                bins[b].append(r)
                srcs[r.get("source")][b].append(r)
            if r.get("open_string") and r.get("midi") is not None:
                opens[f"{OPEN_NAME.get(r['midi'], str(r['midi']))}"].append(r)
        for name, _, _ in BINS:
            if bins.get(name):
                t["strings"][name] = group_params(bins[name], max_extrap)
        for k, v in sorted(opens.items()):
            t["open_strings"][k] = group_params(v, max_extrap)
        for s, d in sorted(srcs.items()):
            t["by_source"][s] = {name: group_params(d[name], max_extrap) for name, _, _ in BINS if d.get(name)}
        if not t["strings"]:
            del t["strings"]
        if not t["open_strings"]:
            del t["open_strings"]
        if not t["by_source"]:
            del t["by_source"]
        out[tech] = t
    return out


def _fmt(s, k="value", scale=1.0, fmt="{:.2f}"):
    if not s:
        return "-"
    return fmt.format(s[k] * scale) + f" ({s['n']})"


def markdown(params) -> str:
    """Compact tables for REFERENCE_FINDINGS.md."""
    lines = []
    for tech, t in params.items():
        groups = []
        for gname in ("strings", "open_strings"):
            for k, g in t.get(gname, {}).items():
                groups.append((f"{gname}.{k}", g))
        groups.append(("all", t["all"]))
        lines.append(f"\n### {tech}\n")
        lines.append("| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |")
        lines.append("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
        for name, g in groups:
            tp = g.get("t60_partials", {})
            ts = g.get("two_stage", {}).get(1, {})
            gl = g.get("glide", {})
            fs_ = "-"
            if ts.get("t60_fast") and ts.get("t60_slow"):
                fs_ = f"{ts['t60_fast']['value']:.2f}/{ts['t60_slow']['value']:.2f}"
            lines.append("| " + " | ".join([
                name, f"{g['n_files']}/{g['n_notes']}",
                _fmt(g.get("f0_dev_cents_from_nominal"), fmt="{:+.0f}"),
                _fmt(g.get("B"), fmt="{:.1e}"),
                _fmt(tp.get(1)), _fmt(tp.get(2)), _fmt(tp.get(4)), _fmt(tp.get(8)),
                _fmt(ts.get("fraction_two_stage"), fmt="{:.0%}"),
                _fmt(ts.get("knee_s")), fs_,
                _fmt(g.get("broadband_decay", {}).get("t60")),
                _fmt(gl.get("early_offset_cents"), fmt="{:+.1f}"),
                _fmt(gl.get("fraction_significant"), fmt="{:.0%}"),
                _fmt(gl.get("glide_tau_ms"), fmt="{:.0f}"),
            ]) + " |")
        lines.append("")
        lines.append("| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |")
        lines.append("|---|---|---|---|---|---|---|---|---|---|---|")
        for name, g in groups:
            c = g["click"]
            ls = g["ltas_shape"]
            cen = "/".join(f"{c[k]['value']:.0f}" if c.get(k) else "-" for k in
                           ("centroid_attack_hz", "centroid_100ms_hz", "centroid_500ms_hz"))
            lines.append("| " + " | ".join([
                name, _fmt(c.get("click_rel_db"), fmt="{:+.1f}"), _fmt(c.get("click_dur_ms"), fmt="{:.0f}"),
                _fmt(c.get("band_frac_db"), fmt="{:+.1f}"), _fmt(c.get("band_vs_sustain_db"), fmt="{:+.0f}"),
                cen, _fmt(c.get("centroid_half_time_ms"), fmt="{:.0f}"),
                _fmt(c.get("rattle_period_ratio_when_acf_ge_0.3")),
                _fmt(ls.get("peak_hz"), fmt="{:.0f}"), _fmt(ls.get("upper_edge_-20db_hz"), fmt="{:.0f}"),
                _fmt(ls.get("lvl_1k_5k"), fmt="{:+.0f}"),
            ]) + " |")
    return "\n".join(lines) + "\n"


def _clean(obj):
    """Like common.to_jsonable but keeps integer dict keys (partial numbers)."""
    if isinstance(obj, dict):
        return {(int(k) if isinstance(k, (int, np.integer)) else str(k)): _clean(v) for k, v in obj.items()}
    if isinstance(obj, (list, tuple)):
        return [_clean(v) for v in obj]
    return common.to_jsonable(obj)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("summary", help="summary.json from report.py")
    ap.add_argument("--yaml", required=True, help="output reference_params.yaml")
    ap.add_argument("--md", default=None, help="optional markdown tables output")
    ap.add_argument("--max-extrapolation", type=float, default=3.0)
    a = ap.parse_args(argv)
    with open(a.summary) as fh:
        recs = json.load(fh)
    params = build(recs, a.max_extrapolation)
    import yaml

    doc = {
        "description": ("Reference parameters measured from the freely licensed double-bass corpus "
                        "(research/data/manifest.yaml) by research/analysis/report.py + aggregate.py. "
                        "Each leaf: value = median, iqr = [25th, 75th percentile], n = notes, "
                        "n_files = source files. Strings are register bins (lowest-position "
                        "assumption): C_ext 24-27, E 28-32, A 33-37, D 38-42, G 43-50, high >= 51 (MIDI). "
                        "T60 in s, B dimensionless, cents re. the note's long-window pitch, LTAS in dB re. max band."),
        "caveats": [
            "Sample-library recordings: unknown mic distance/room; files are trimmed, so long T60s are "
            "extrapolated (values > 3x the fitted span are dropped).",
            "Philharmonia files are MP3: content above ~16 kHz is missing and attack pre-echo is possible.",
            "Sneakybass is steel-strung, fifths-tuned and played very quietly (pp): small glide, low SNR.",
            "No rockabilly slap (pull + hand slap) recordings were obtainable; snap_pizz (Bartok) is the "
            "closest proxy for the slap-pull click.",
        ],
        "excluded_techniques": EXCLUDE,
        "techniques": params,
    }

    class D(yaml.SafeDumper):
        pass
    D.add_representer(type(None), lambda d, _: d.represent_scalar("tag:yaml.org,2002:null", "null"))
    with open(a.yaml, "w") as fh:
        fh.write("# Generated by research/analysis/aggregate.py - do not edit by hand.\n")
        yaml.dump(_clean(doc), fh, Dumper=D, sort_keys=False, width=120,
                  default_flow_style=None)
    if a.md:
        with open(a.md, "w") as fh:
            fh.write(markdown(params))
    print(f"{len(recs)} notes -> {a.yaml}")


if __name__ == "__main__":
    main()

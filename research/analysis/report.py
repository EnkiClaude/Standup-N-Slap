"""Run every analysis on a file or directory and write JSON + PNG reports.

Usage::

    python research/analysis/report.py <wav|dir> --out <dir>
        [--manifest research/data/manifest.yaml]   # f0 hints + labels
        [--f0 41.2] [--segment] [--no-plots] [--jobs 4]

For each audio file (wav/flac/aif/ogg/mp3, recursive for directories):

- ``<out>/<name>.json``: partials (f0, B, per-partial T60 incl. two-stage
  fits, T60(f) curve), pitch glide, transient/click metrics and LTAS
  (1/3 and 1/6 octave). Phrase files (``--segment`` or manifest
  ``segment: true``) are split at onsets and each note is analysed.
- ``<out>/<name>.png``: spectrogram with tracked partials, decay fits for
  partials 1/2/4/8, glide trajectory + fit, HF envelope and spectral
  centroid, click spectrum (attack vs sustain) and LTAS.
- ``<out>/summary.json``: one flat record per analysed note, for
  aggregation (see aggregate.py).

The f0 hint comes from ``--f0``, the manifest's ``midi`` field, or none
(full-range search). Works the same on synthetic renders from
research/prototypes/ - point it at research/renders/.
"""
from __future__ import annotations

import argparse
import json
import os
import sys
import traceback
from concurrent.futures import ProcessPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import common  # noqa: E402
import ltas as ltas_mod  # noqa: E402
import partials  # noqa: E402
import pitch_glide  # noqa: E402
import transients  # noqa: E402


# --------------------------------------------------------------------------
# Manifest
# --------------------------------------------------------------------------

def load_manifest(path: str | None, root: str) -> dict:
    """Map absolute audio path -> manifest entry. Entries with a ``decoded``
    path (MP3 decoded to WAV) are registered under both paths."""
    if not path:
        return {}
    import yaml
    with open(path) as fh:
        m = yaml.safe_load(fh)
    out = {}
    for e in m.get("files", []):
        for key in ("path", "decoded"):
            if e.get(key):
                out[os.path.abspath(os.path.join(root, e[key]))] = e
    return out


def find_audio(target: str) -> list[str]:
    if os.path.isfile(target):
        return [os.path.abspath(target)]
    files = []
    for dp, _, fns in os.walk(target):
        for fn in fns:
            if fn.lower().endswith(common.AUDIO_EXTS):
                files.append(os.path.abspath(os.path.join(dp, fn)))
    return sorted(files)


# --------------------------------------------------------------------------
# Analysis of one note
# --------------------------------------------------------------------------

def analyze_note(x: np.ndarray, fs: int, f0_hint: float | None,
                 onset: float | None = None, hint_range_cents: float = 150.0) -> dict:
    if onset is None:
        onset = transients.detect_onset(x, fs)
    est = partials.estimate_f0(x, fs, f0_hint=f0_hint, onset=onset,
                               hint_range_cents=hint_range_cents)
    pr = partials.analyze_partials(x, fs, f0_hint=est["f0"], onset=onset)
    gl = pitch_glide.analyze_glide(x, fs, pr["f0"], pr["B"], onset)
    tr = transients.analyze_transient(x, fs, onset=onset, f0=pr["f0"])
    l3 = ltas_mod.ltas(x, fs, frac=3)
    l6 = ltas_mod.ltas(x, fs, frac=6)
    return {"x": x, "fs": fs, "onset": onset, "partials": pr, "glide": gl,
            "transient": tr, "ltas3": l3, "ltas6": l6}


def note_summary(res: dict) -> dict:
    pr = partials.summary(res["partials"])
    return {
        "onset_s": res["onset"],
        "duration_s": len(res["x"]) / res["fs"],
        "partials": pr,
        "glide": pitch_glide.summary(res["glide"]),
        "transient": transients.summary(res["transient"]),
        "ltas_third_octave": common.to_jsonable({"fc": res["ltas3"]["fc"],
                                                 "level_db": res["ltas3"]["level_db"]}),
        "ltas_sixth_octave": common.to_jsonable({"fc": res["ltas6"]["fc"],
                                                 "level_db": res["ltas6"]["level_db"]}),
        "ltas_shape": common.to_jsonable(ltas_mod.shape_summary(res["ltas3"])),
    }


def flat_record(path: str, meta: dict, note_idx: int, s: dict) -> dict:
    """Flatten one note summary to a table row."""
    p, g, t = s["partials"], s["glide"], s["transient"]
    rec = {"file": path, "note_idx": note_idx,
           "source": meta.get("source"), "technique": meta.get("technique"),
           "midi": meta.get("midi"), "string": meta.get("string"),
           "open_string": meta.get("open_string"), "dynamic": meta.get("dynamic"),
           "midi_from_f0": bool(meta.get("midi_from_f0", False)),
           "f0": p["f0"], "B": p["B"], "n_peaks": p["n_peaks"],
           "duration_s": s["duration_s"]}
    for n in ("1", "2", "3", "4", "6", "8", "12", "16"):
        d = p["decay"].get(n, {})
        rec[f"t60_{n}"] = d.get("t60")
        rec[f"two_stage_{n}"] = d.get("two_stage")
        rec[f"t60_fast_{n}"] = d.get("t60_fast")
        rec[f"t60_slow_{n}"] = d.get("t60_slow")
        rec[f"knee_s_{n}"] = d.get("knee_s")
        rec[f"knee_db_{n}"] = d.get("knee_db")
        rec[f"fit_end_s_{n}"] = d.get("fit_end_s")
    bb = p["broadband_decay"]
    rec.update({"bb_t60": bb.get("t60"), "bb_two_stage": bb.get("two_stage"),
                "bb_t60_fast": bb.get("t60_fast"), "bb_t60_slow": bb.get("t60_slow"),
                "bb_knee_s": bb.get("knee_s"), "bb_knee_db": bb.get("knee_db")})
    c = p["t60_curve"]
    rec.update({"t60c_T0": c.get("T0"), "t60c_fc": c.get("fc"), "t60c_p": c.get("p")})
    rec.update({"glide_cents": g.get("glide_cents"), "glide_tau_ms": g.get("glide_tau_ms"),
                "glide_sig": g.get("significant"), "glide_cents_50ms": g.get("glide_cents_50ms"),
                "glide_t_min_ms": g.get("t_min_ms"), "glide_offset_t_min": g.get("offset_at_t_min_cents"), "glide_final_cents": g.get("final_offset_cents"),
                "glide_early_cents": g.get("early_offset_cents"),
                "glide_jitter": float(np.median(g["jitter_cents"])) if g.get("jitter_cents") else None})
    for k in ("click_dur_ms", "click_rel_db", "band_frac_db", "band_vs_sustain_db",
              "centroid_attack_hz", "centroid_100ms_hz", "centroid_500ms_hz",
              "centroid_half_time_ms", "click_peak_hz", "rattle_period_ratio",
              "rattle_acf", "n_rebounds"):
        rec[k] = t.get(k)
    rec.update({f"ltas_{k}": v for k, v in s["ltas_shape"].items()})
    rec["ltas3_fc"] = s["ltas_third_octave"]["fc"]
    rec["ltas3_db"] = s["ltas_third_octave"]["level_db"]
    rec["partial_amps_100ms_db"] = p["partial_amps_100ms_db"]
    return rec


# --------------------------------------------------------------------------
# Plots
# --------------------------------------------------------------------------

def plot_note(res: dict, title: str, png: str) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from scipy import signal

    C = common.PALETTE
    x, fs, on = res["x"], res["fs"], res["onset"]
    pr, gl, tr = res["partials"], res["glide"], res["transient"]
    plt.rcParams.update({"font.size": 8, "axes.edgecolor": "#9c9c9c",
                         "axes.labelcolor": "#333333", "xtick.color": "#555555",
                         "ytick.color": "#555555", "axes.grid": True,
                         "grid.color": common.GRID, "grid.linewidth": 0.6,
                         "axes.spines.top": False, "axes.spines.right": False})
    fig, ax = plt.subplots(3, 2, figsize=(12, 11))
    fig.suptitle(title, fontsize=10)

    # 1 spectrogram + tracked partials
    a = ax[0, 0]
    f0 = pr["f0"]
    nper = int(min(2 ** np.ceil(np.log2(4 * fs / f0)), 2 ** np.floor(np.log2(len(x)))))
    f, t, S = signal.spectrogram(x, fs, nperseg=nper, noverlap=nper * 7 // 8, window="hann")
    fmax = min(fs / 2, 16.5 * f0 * 1.1)
    m = f <= fmax
    Sd = 10 * np.log10(S[m] + 1e-20)
    a.pcolormesh(t - on, f[m], Sd, vmin=Sd.max() - 80, vmax=Sd.max(), cmap="Greys", shading="auto")
    trk = pr["track"]
    for i, n in enumerate(trk["n"]):
        ok = trk["amp_db"][i] > np.percentile(trk["noise_db"][i], 5) + 10
        a.plot(pr["t_rel"][ok], trk["freq"][i][ok], ".", ms=1.5, color=C[0])
    a.set_ylim(0, fmax)
    a.set_xlim(-0.05, min(t[-1] - on, 4.0))
    a.set_xlabel("time from onset (s)")
    a.set_ylabel("Hz")
    B = pr["B"]
    a.set_title(f"Spectrogram + tracked partials  f0={f0:.2f} Hz  B={B:.2e}" if np.isfinite(B)
                else f"Spectrogram + tracked partials  f0={f0:.2f} Hz  B=n/a")

    # 2 decay fits
    a = ax[0, 1]
    xr = 0.85 * min(pr["t_rel"][-1], 6.0)  # keep T60 labels inside the axes
    for ci, n in enumerate((1, 2, 4, 8)):
        if n > len(trk["n"]):
            continue
        y = trk["amp_db"][n - 1]
        a.plot(pr["t_rel"], y, color=C[ci], lw=1.0, label=f"partial {n}")
        d = pr["decay"].get(n)
        if d and np.isfinite(d["t60"]):
            tt = np.array([d["fit_start_s"], d["fit_end_s"]])
            y0 = d["peak_db"]
            if d["two_stage"]:
                tk = d["knee_s"]
                yk = d["peak_db"] + d["knee_db"]
                ts = np.array([d["fit_start_s"], tk, d["fit_end_s"]])
                ys = np.array([yk + 60 / d["t60_fast"] * (tk - d["fit_start_s"]), yk,
                               yk - (60 / d["t60_slow"] if np.isfinite(d["t60_slow"]) else 0) * (d["fit_end_s"] - tk)])
                a.plot(ts, ys, "--", color="#333333", lw=1.0)
                a.text(min(d["fit_end_s"], xr), ys[-1], f" {d['t60_fast']:.2f}/{d['t60_slow']:.2f}s",
                       fontsize=7, color="#333333", va="center")
            else:
                a.plot(tt, y0 - 60 / d["t60"] * (tt - tt[0]), "--", color="#333333", lw=1.0)
                a.text(min(tt[-1], xr), y0 - 60 / d["t60"] * (tt[-1] - tt[0]), f" {d['t60']:.2f}s",
                       fontsize=7, color="#333333", va="center")
    top = np.nanmax(trk["amp_db"][:min(8, len(trk["n"]))])
    a.set_ylim(top - 90, top + 5)
    a.set_xlim(-0.05, min(pr["t_rel"][-1], 6.0))
    a.set_xlabel("time from onset (s)")
    a.set_ylabel("partial level (dB)")
    a.set_title("Partial envelopes and decay fits (dashed; T60 fast/slow if two-stage)")
    a.legend(loc="upper right", frameon=False)

    # 3 glide
    a = ax[1, 0]
    a.plot(gl["t"] * 1e3, gl["cents"], color=C[0], lw=1.2, label="measured f0")
    fit = gl["fit"]
    if np.isfinite(fit["c0"]):
        tt = np.linspace(0, fit["fit_t_max"], 200)
        a.plot(tt * 1e3, fit["c0"] * np.exp(-tt / fit["tau_s"]) + fit["c_inf"], "--", color=C[1],
               lw=1.2, label=f"fit: {fit['c0']:.1f} c, tau={fit['tau_s'] * 1e3:.0f} ms")
        a.axvline(fit["fit_t_min"] * 1e3, color="#9c9c9c", lw=0.8, ls=":")
    lo = np.nanpercentile(gl["cents"], 2)
    hi = np.nanpercentile(gl["cents"], 98)
    a.set_ylim(min(lo, -10) - 5, max(hi, 10) + 5)
    a.set_xlabel("time from onset (ms)")
    a.set_ylabel("cents re. long-window f0")
    a.set_title(f"Pitch glide (partials {gl['partials_used']}; dotted = fit start)")
    a.legend(loc="upper right", frameon=False)

    # 4 HF envelope + centroid
    a = ax[1, 1]
    te = tr["_t_env"]
    sel = (te > -0.01) & (te < 0.3)
    a.plot(te[sel] * 1e3, tr["_hp_env_db"][sel] - tr["hp_peak_db"], color=C[0], lw=1.0,
           label="> 2 kHz envelope (dB re. peak)")
    a.axvline(tr["click_dur_ms"], color=C[0], ls=":", lw=1)
    a.set_ylim(-60, 5)
    a.set_xlabel("time from onset (ms)")
    a.set_ylabel("dB")
    a2 = a.twinx()
    a2.plot(tr["_t_centroid"] * 1e3, tr["_centroid"], color=C[1], lw=1.2, label="spectral centroid")
    a2.set_ylabel("centroid (Hz)")
    a2.set_xlim(-10, 300)
    a2.grid(False)
    a.set_title(f"Attack: click {tr['click_dur_ms']:.1f} ms, {tr['click_rel_db']:.1f} dB re note; "
                f"rattle lag/T={tr['rattle_period_ratio']:.2f}")
    h1, l1 = a.get_legend_handles_labels()
    h2, l2 = a2.get_legend_handles_labels()
    a.legend(h1 + h2, l1 + l2, loc="upper right", frameon=False)

    # 5 click spectrum
    a = ax[2, 0]
    fc = tr["_spec_fc"]
    a.semilogx(fc, tr["_spec_transient_db"], color=C[0], lw=1.2, label="first 30 ms")
    a.semilogx(fc, tr["_spec_sustain_db"], color=C[1], lw=1.2, label="sustain (100 ms later)")
    a.axvspan(2000, 10000, color=C[2], alpha=0.08, lw=0)
    mx = np.nanmax(tr["_spec_transient_db"])
    a.set_ylim(mx - 90, mx + 5)
    a.set_xlabel("Hz")
    a.set_ylabel("1/6-oct level (dB)")
    a.set_title(f"Click spectrum (shaded 2-10 kHz); attack-minus-sustain peak {tr['click_peak_hz']:.0f} Hz")
    a.legend(loc="lower left", frameon=False)

    # 6 LTAS
    a = ax[2, 1]
    a.semilogx(res["ltas6"]["fc"], res["ltas6"]["level_db"], color=C[0], lw=1.0, label="1/6 octave")
    a.semilogx(res["ltas3"]["fc"], res["ltas3"]["level_db"], "o-", ms=3, color=C[1], lw=1.2,
               label="1/3 octave")
    a.axvspan(40, 5000, color=C[2], alpha=0.06, lw=0)
    a.set_ylim(-80, 5)
    a.set_xlabel("Hz")
    a.set_ylabel("dB re. max band")
    a.set_title("Long-term average spectrum (shaded: 40 Hz-5 kHz comparison range)")
    a.legend(loc="lower left", frameon=False)

    fig.tight_layout(rect=(0, 0, 1, 0.97))
    fig.savefig(png, dpi=90)
    plt.close(fig)


# --------------------------------------------------------------------------
# File driver
# --------------------------------------------------------------------------

def analyze_file(path: str, meta: dict, out_dir: str, f0_cli: float | None,
                 segment: bool, plots: bool, root: str, base: str,
                 max_notes: int = 12) -> list[dict]:
    x, fs = common.load_audio(path)
    rel = os.path.relpath(path, root)
    # output name: path relative to the analysed directory, flattened
    stem = os.path.relpath(path, base).replace(os.sep, "__").rsplit(".", 1)[0]
    f0_hint = f0_cli or (common.midi_to_hz(meta["midi"]) if meta.get("midi") is not None else None)
    seg_mode = segment or bool(meta.get("segment"))
    notes = []
    if seg_mode:
        ons = transients.detect_onsets(x, fs)
        bounds = ons + [len(x) / fs]
        for i, o in enumerate(ons[:max_notes]):
            a = max(0, int((o - 0.05) * fs))
            b = int(bounds[i + 1] * fs) - int(0.005 * fs)
            if (b - a) / fs < 0.25:  # too short for decay/glide analysis
                continue
            notes.append((i, x[a:b], o - a / fs, o, f"{stem} note {i} @ {o:.2f}s"))
    else:
        notes.append((0, x, None, None, stem))
    out, recs = [], []
    for i, xs, on, t_abs, label in notes:
        res = analyze_note(xs, fs, f0_hint, onset=on,
                           hint_range_cents=1300.0 if seg_mode else 150.0)
        s = note_summary(res)
        s["note_idx"] = i
        s["onset_in_file_s"] = t_abs
        out.append(s)
        m = dict(meta)
        if seg_mode:
            # phrase notes need not be the file's named pitch: label them by
            # the measured f0 instead, and never as an open string
            f0m = s["partials"]["f0"]
            m.update(midi=int(round(common.hz_to_midi(f0m))) if f0m else None,
                     midi_from_f0=True, open_string=False, string=None)
        recs.append(flat_record(rel, m, i, s))
        if plots:
            png = os.path.join(out_dir, f"{stem}.png" if not seg_mode else f"{stem}__n{i}.png")
            plot_note(res, label + (f"  [{meta.get('technique')}, {meta.get('source')}]" if meta else ""), png)
    with open(os.path.join(out_dir, f"{stem}.json"), "w") as fh:
        json.dump({"file": rel, "fs": fs, "meta": common.to_jsonable(meta), "notes": out}, fh, indent=1)
    return recs


def _worker(args):
    path = args[0]
    try:
        return analyze_file(*args)
    except Exception:
        sys.stderr.write(f"FAILED {path}\n{traceback.format_exc()}\n")
        return []


def main(argv=None):
    ap = argparse.ArgumentParser(description="Analyse plucked/slapped bass notes.")
    ap.add_argument("target", help="audio file or directory")
    ap.add_argument("--out", required=True, help="output directory")
    ap.add_argument("--manifest", default=None, help="manifest.yaml with labels / MIDI notes")
    ap.add_argument("--root", default=None, help="repo root for manifest paths (default: cwd)")
    ap.add_argument("--f0", type=float, default=None, help="f0 hint (Hz) for all files")
    ap.add_argument("--segment", action="store_true", help="split phrases at onsets")
    ap.add_argument("--max-notes", type=int, default=12, help="max notes analysed per phrase")
    ap.add_argument("--no-plots", action="store_true")
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) - 1))
    ap.add_argument("--include", default=None, help="only files whose path contains this")
    a = ap.parse_args(argv)
    root = os.path.abspath(a.root or os.getcwd())
    os.makedirs(a.out, exist_ok=True)
    man = load_manifest(a.manifest, root)
    files = find_audio(a.target)
    if man:
        # if both an MP3 and its decoded WAV exist, analyse only the WAV
        decoded_src = {os.path.abspath(os.path.join(root, e["path"]))
                       for e in man.values() if e.get("decoded")}
        files = [f for f in files if f not in decoded_src]
    if a.include:
        files = [f for f in files if a.include in f]
    base = os.path.abspath(a.target if os.path.isdir(a.target) else os.path.dirname(a.target))
    jobs = [(f, man.get(f, {}), a.out, a.f0, a.segment, not a.no_plots, root, base, a.max_notes)
            for f in files]
    recs = []
    if a.jobs > 1 and len(jobs) > 1:
        with ProcessPoolExecutor(a.jobs) as ex:
            for r in ex.map(_worker, jobs):
                recs.extend(r)
    else:
        for j in jobs:
            recs.extend(_worker(j))
    with open(os.path.join(a.out, "summary.json"), "w") as fh:
        json.dump(common.to_jsonable(recs), fh, indent=1)
    print(f"analysed {len(files)} files, {len(recs)} notes -> {a.out}")


if __name__ == "__main__":
    main()

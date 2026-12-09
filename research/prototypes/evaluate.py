"""Phase-1 objective evaluation of the three string cores.

  python research/prototypes/evaluate.py [--quick] [--out research/renders/eval]

1. Slap accuracy vs. a high-resolution reference (FDTD, 192 kHz, 24 kHz band):
   contact duration, number of rebounds, click level (2–10 kHz, first 50 ms, re: note),
   1/3-octave spectrum error of the first 100 ms of the mic signal.
2. Pizz behaviour: fundamental T60 vs. the target curve, initial pitch glide on a hard
   steel pluck.
3. CPU: wall time / audio time of the (unvectorised, numba) inner loop, per string.
4. Robustness: random-parameter fuzz; every output must stay finite and bounded.
Writes results JSON + a markdown table.
"""
from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

import numpy as np
from scipy import signal

sys.path.insert(0, str(Path(__file__).parent))
import dwg_core  # noqa: E402
import fdtd_core  # noqa: E402
import modal_core  # noqa: E402
from common import (ACTION_SLAP_LOW, GUT, STEEL, StringSetup, mic_model,  # noqa: E402
                    pizz, slap_pull)

FS_OUT = 48000


def third_octave_db(x: np.ndarray, fs: float, fmin=63.0, fmax=16000.0) -> np.ndarray:
    n = 1 << int(np.ceil(np.log2(len(x))))
    X = np.abs(np.fft.rfft(x * np.hanning(len(x)), n)) ** 2
    f = np.fft.rfftfreq(n, 1 / fs)
    centres = fmin * 2 ** (np.arange(0, np.log2(fmax / fmin) * 3 + 1) / 3)
    out = []
    for fc in centres:
        sel = (f >= fc * 2 ** (-1 / 6)) & (f < fc * 2 ** (1 / 6))
        out.append(10 * np.log10(X[sel].sum() + 1e-30))
    return np.array(out)


def contact_stats(col: np.ndarray, fs: float) -> tuple[float, int]:
    on = col > 1e-6 * (np.max(np.abs(col)) + 1e-30)
    idx = np.nonzero(on)[0]
    if len(idx) == 0:
        return 0.0, 0
    gaps = np.diff(idx) > int(0.0002 * fs)  # separate bursts if > 0.2 ms apart
    return (idx[-1] - idx[0]) / fs * 1e3, int(gaps.sum() + 1)


def band_level(x: np.ndarray, fs: float, lo: float, hi: float) -> float:
    sos = signal.butter(4, [lo, hi], btype="bandpass", fs=fs, output="sos")
    y = signal.sosfilt(sos, x)
    return float(np.sqrt(np.mean(y ** 2)) + 1e-30)


def slap_metrics(out, fs) -> dict:
    mic = mic_model(out)
    n50 = int(0.05 * fs)
    click = band_level(mic[:n50], fs, 2000, min(10000, 0.45 * fs))
    note_rms = float(np.sqrt(np.mean(mic[: int(0.5 * fs)] ** 2)) + 1e-30)
    dur, rebounds = contact_stats(out.collision, fs)
    spec = third_octave_db(mic[: int(0.1 * fs)], fs, fmax=min(16000.0, 0.45 * fs))
    return {"contact_ms": dur, "rebounds": rebounds,
            "click_db_re_note": 20 * np.log10(click / note_rms), "spec": spec,
            "peak_contact_N": float(np.max(out.collision))}


def fundamental_t60(out, f0: float) -> float:
    y = out.bridge_h + out.bridge_v
    fs = out.fs
    win = int(round(20 * fs / f0))

    def amp(t):
        seg = y[int(t * fs): int(t * fs) + win]
        n = np.arange(len(seg))
        return np.abs(np.sum(seg * np.exp(-2j * np.pi * f0 * n / fs)))
    a0, a1 = amp(0.2), amp(1.2)
    drop = 20 * np.log10(a0 / max(a1, 1e-30))
    return 60.0 / max(drop, 1e-6)


def glide_cents(out, f0: float) -> float:
    """f0 during 10–60 ms vs. 600–900 ms, from the 2nd partial's phase slope."""
    y = out.bridge_h
    fs = out.fs

    def freq(t0, t1):
        seg = y[int(t0 * fs): int(t1 * fs)]
        n = len(seg)
        z = 8 * n
        X = np.abs(np.fft.rfft(seg * np.hanning(n), z))
        f = np.fft.rfftfreq(z, 1 / fs)
        sel = (f > 2 * f0 * 0.97) & (f < 2 * f0 * 1.03)
        i = np.argmax(X[sel])
        return f[sel][i] / 2
    return 1200 * np.log2(freq(0.01, 0.11) / freq(0.6, 0.9))


CORES = {
    "dwg_k4": lambda s, e, d: dwg_core.simulate(s, e, d, fs=96000, n_contact=4),
    "modal_k8": lambda s, e, d: modal_core.simulate(s, e, d, fs=96000, n_contact=8),
    "modal_k16": lambda s, e, d: modal_core.simulate(s, e, d, fs=96000, n_contact=16),
    "modal_k32": lambda s, e, d: modal_core.simulate(s, e, d, fs=96000, n_contact=32),
    "modal_k64": lambda s, e, d: modal_core.simulate(s, e, d, fs=96000, n_contact=64),
    "modal_k16_48k": lambda s, e, d: modal_core.simulate(s, e, d, fs=48000, n_contact=16, f_max=10000),
    "fdtd_96k": lambda s, e, d: fdtd_core.simulate(s, e, d, fs=96000),
    "fdtd_48k": lambda s, e, d: fdtd_core.simulate(s, e, d, fs=48000, f_max=10000),
}
REFERENCE = lambda s, e, d: fdtd_core.simulate(s, e, d, fs=192000, f_max=24000)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--quick", action="store_true", help="A string only, short fuzz")
    ap.add_argument("--out", default=str(Path(__file__).resolve().parents[1] / "renders" / "eval"))
    args = ap.parse_args()
    outdir = Path(args.out)
    outdir.mkdir(parents=True, exist_ok=True)
    strings = ["A"] if args.quick else ["E", "A", "D", "G"]

    # warm up JIT so CPU numbers exclude compilation
    for f in list(CORES.values()) + [REFERENCE]:
        f(StringSetup("G", 0, GUT, dict(ACTION_SLAP_LOW)), slap_pull(0.8), 0.02)

    results: dict = {"slap": {}, "pizz": {}, "cpu": {}, "fuzz": {}}

    # ---- 1. slap accuracy
    for st in strings:
        setup = StringSetup(st, 0, GUT, dict(ACTION_SLAP_LOW))
        ref = REFERENCE(setup, slap_pull(0.8), 0.6)
        refm = slap_metrics(ref, ref.fs)
        results["slap"].setdefault("reference", {})[st] = {k: v for k, v in refm.items() if k != "spec"}
        for name, fn in CORES.items():
            o = fn(setup, slap_pull(0.8), 0.6)
            m = slap_metrics(o, o.fs)
            nb = min(len(m["spec"]), len(refm["spec"]))
            d = (m["spec"][:nb] - m["spec"][:nb].max()) - (refm["spec"][:nb] - refm["spec"][:nb].max())
            r = {k: v for k, v in m.items() if k != "spec"}
            r["spec_err_db_rms"] = float(np.sqrt(np.mean(d ** 2)))
            r["cpu_rt"] = o.seconds_cpu / 0.6
            results["slap"].setdefault(name, {})[st] = r
            print(f"slap {st} {name:14s} contact={r['contact_ms']:6.1f}ms rebounds={r['rebounds']:3d} "
                  f"click={r['click_db_re_note']:6.1f}dB specErr={r['spec_err_db_rms']:5.2f}dB "
                  f"cpuRT={r['cpu_rt']:.3f}   [ref contact={refm['contact_ms']:.1f} "
                  f"rebounds={refm['rebounds']} click={refm['click_db_re_note']:.1f}]", flush=True)

    # ---- 2. pizz: T60 and glide (steel, hard pluck)
    for st in strings:
        setup = StringSetup(st, 0, STEEL)
        target = float(setup.t60(setup.f0))
        for name in ["dwg_k4", "modal_k16", "fdtd_96k"]:
            o = CORES[name](setup, pizz(1.0), 1.6)
            t60 = fundamental_t60(o, setup.f0)
            gl = glide_cents(o, setup.f0)
            results["pizz"].setdefault(name, {})[st] = {"t60": t60, "t60_target": target, "glide_cents": gl,
                                                        "cpu_rt": o.seconds_cpu / 1.6}
            print(f"pizz {st} {name:10s} T60={t60:5.2f}s (target {target:.2f}) glide={gl:+5.1f}c "
                  f"cpuRT={o.seconds_cpu/1.6:.3f}", flush=True)

    # ---- 4. fuzz
    rng = np.random.default_rng(1)
    n_fuzz = 6 if args.quick else 25
    for name in ["dwg_k4", "modal_k16", "fdtd_96k"]:
        fails = 0
        for _ in range(n_fuzz):
            st = rng.choice(list("EADG"))
            mat = GUT if rng.random() < 0.5 else STEEL
            action = {k: v * rng.uniform(0.05, 1.5) for k, v in ACTION_SLAP_LOW.items()}
            setup = StringSetup(st, int(rng.integers(0, 13)), mat, action)
            exc = slap_pull(float(rng.uniform(0, 1.5))) if rng.random() < 0.6 else pizz(float(rng.uniform(0, 1.5)))
            exc.position = float(rng.uniform(0.18, 0.5))
            exc.width = float(rng.uniform(0.005, 0.1))
            o = CORES[name](setup, exc, 0.25)
            y = np.concatenate([o.bridge_v, o.bridge_h])
            if not (np.all(np.isfinite(y)) and np.max(np.abs(y)) < 1e5):
                fails += 1
        results["fuzz"][name] = {"runs": n_fuzz, "failures": fails}
        print(f"fuzz {name}: {fails}/{n_fuzz} failures", flush=True)

    (outdir / "results.json").write_text(json.dumps(results, indent=1, default=float))
    print(f"wrote {outdir/'results.json'}")


if __name__ == "__main__":
    main()

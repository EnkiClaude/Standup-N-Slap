"""Render listening material for the Phase-1 blind comparison.

  python research/prototypes/render_suite.py [--cores dwg,modal,fdtd,hybrid] [--out research/renders/listening]

Per core: single notes (steel pizz, gut slap pull, Bartók snap, ghost note) on the four open
strings, a four-string hand slap, and a 4-bar rockabilly 'note–slap–slap' triplet groove.
Each file is the 'mic' signal; *_blend files add the fingerboard slap pickup like a
K&K/Shadow two-channel rig. A randomised file order + answer key is written for blind tests.
"""
from __future__ import annotations

import argparse
import json
import random
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
import dwg_core  # noqa: E402
import fdtd_core  # noqa: E402
import modal_core  # noqa: E402
from common import (ACTION_SLAP_LOW, GUT, OPEN_MIDI, STEEL, STRING_ORDER,  # noqa: E402
                    CoreOutput, Excitation, StringSetup, fingerboard_pickup, ghost, hand_slap,
                    hand_slap_residual, mic_model, pizz, slap_pull, snap, to_output_rate,
                    write_wav)

FS_SIM = 96000.0
FS_OUT = 48000


def sim_hybrid(setup: StringSetup, exc: Excitation, dur: float) -> CoreOutput:
    """Vertical polarisation (the one that hits the board) in FDTD; horizontal in modal."""
    ev = Excitation(**{**exc.__dict__, "amplitude_h": 0.0})
    eh = Excitation(**{**exc.__dict__, "amplitude_v": 0.0, "velocity_v": 0.0, "force_peak": 0.0})
    v = fdtd_core.simulate(setup, ev, dur, fs=FS_SIM)
    h = modal_core.simulate(setup, eh, dur, fs=FS_SIM, collision=False)
    return CoreOutput(fs=FS_SIM, bridge_v=v.bridge_v, bridge_h=h.bridge_h, collision=v.collision,
                      pickup_vel=v.pickup_vel + h.pickup_vel, seconds_cpu=v.seconds_cpu + h.seconds_cpu)


SIMS = {
    "dwg": lambda s, e, d: dwg_core.simulate(s, e, d, fs=FS_SIM),
    "modal": lambda s, e, d: modal_core.simulate(s, e, d, fs=FS_SIM),
    "fdtd": lambda s, e, d: fdtd_core.simulate(s, e, d, fs=FS_SIM),
    "hybrid": sim_hybrid,
}


def render_event(sim, setup, exc, dur, blend=0.35):
    o = sim(setup, exc, dur)
    mic = mic_model(o)
    fb = fingerboard_pickup(o)
    fb *= np.max(np.abs(mic)) / (np.max(np.abs(fb)) + 1e-12)
    return mic, mic + blend * fb, o.seconds_cpu


def string_for(midi: int) -> tuple[str, int]:
    for s in reversed(STRING_ORDER):
        if 0 <= midi - OPEN_MIDI[s] <= 24:
            return s, midi - OPEN_MIDI[s]
    raise ValueError(midi)


def groove(sim, bpm=170.0, bars=4, seed=3):
    """Rockabilly triplet slap: note (slap pull) on the beat, two hand slaps on the
    2nd and 3rd triplet. I–IV arpeggio 1-3-5-6 (E: E G# B C#, A: A C# E F#)."""
    rng = np.random.default_rng(seed)
    beat = 60.0 / bpm
    total = bars * 4 * beat + 1.0
    n = int(total * FS_SIM)
    mic = np.zeros(n)
    blend = np.zeros(n)
    line = [28, 32, 35, 37] * 2 + [33, 37, 40, 42] * 2
    events = []  # (time, kind, midi)
    for i in range(bars * 4):
        t = i * beat
        events.append((t, "note", line[i % len(line)]))
        events.append((t + beat / 3, "hand", None))
        events.append((t + 2 * beat / 3, "hand", None))
    cpu = 0.0

    def add(sig_mic, sig_blend, t0, t_end):
        i0 = int(t0 * FS_SIM)
        i1 = min(n, int(t_end * FS_SIM), i0 + len(sig_mic))
        L = i1 - i0
        fade = np.ones(L)
        nf = min(L, int(0.004 * FS_SIM))
        if nf > 0:  # always fade: truncating ringing filters is an audible step
            fade[-nf:] = np.linspace(1, 0, nf)
        mic[i0:i1] += sig_mic[:L] * fade
        blend[i0:i1] += sig_blend[:L] * fade

    for idx, (t, kind, midi) in enumerate(events):
        nxt = events[idx + 1][0] if idx + 1 < len(events) else total
        # a hand slap mutes everything; a note rings until the next hand slap
        t_end = nxt + 0.004
        vel = float(np.clip(0.75 + 0.1 * rng.standard_normal(), 0.3, 1.0))
        if kind == "note":
            s, semi = string_for(midi)
            setup = StringSetup(s, semi, GUT, dict(ACTION_SLAP_LOW))
            exc = slap_pull(vel)
            exc.position *= 1 + 0.05 * rng.standard_normal()
            m, b, c = render_event(sim, setup, exc, min(0.6, t_end - t + 0.01))
            add(m, b, t, t_end)
            cpu += c
        else:
            for s in STRING_ORDER:
                setup = StringSetup(s, 0, GUT, dict(ACTION_SLAP_LOW))
                exc = hand_slap(vel * 0.8)
                exc.position *= 1 + 0.05 * rng.standard_normal()
                m, b, c = render_event(sim, setup, exc, 0.15)
                add(m * 0.5, b * 0.5, t, min(t + 0.15, t_end))
                cpu += c
            # wood/skin clack the string model does not produce, scaled to the mic level
            res = hand_slap_residual(FS_SIM, n, t, 1.0, seed=int(rng.integers(1 << 30)))
            ref = np.max(np.abs(mic)) + 1e-9
            mic += 0.12 * ref * res
            blend += 0.2 * ref * res
    return to_output_rate(mic, FS_SIM, FS_OUT), to_output_rate(blend, FS_SIM, FS_OUT), cpu, total


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--cores", default="dwg,modal,fdtd,hybrid")
    ap.add_argument("--out", default=str(Path(__file__).resolve().parents[1] / "renders" / "listening"))
    args = ap.parse_args()
    out = Path(args.out)
    cores = args.cores.split(",")
    blind = []
    cpu_report = {}
    for core in cores:
        sim = SIMS[core]
        d = out / core
        for st in STRING_ORDER:
            for name, exc, mat, dur in [("pizz", pizz(0.7), STEEL, 2.5), ("slap", slap_pull(0.85), GUT, 1.5),
                                         ("snap", snap(1.0), STEEL, 1.5), ("ghost", ghost(0.6), STEEL, 0.5)]:
                setup = StringSetup(st, 0, mat, dict(ACTION_SLAP_LOW))
                m, b, _ = render_event(sim, setup, exc, dur)
                write_wav(d / f"{name}_{st}.wav", to_output_rate(m, FS_SIM, FS_OUT))
                if name in ("slap", "snap"):
                    write_wav(d / f"{name}_{st}_blend.wav", to_output_rate(b, FS_SIM, FS_OUT))
                if name in ("pizz", "slap") and st in ("E", "A"):
                    blind.append((core, f"{name}_{st}", str(d / f"{name}_{st}.wav")))
        hs_m = 0
        hs_b = 0
        for st in STRING_ORDER:
            m, b, _ = render_event(sim, StringSetup(st, 0, GUT, dict(ACTION_SLAP_LOW)), hand_slap(0.8), 0.3)
            hs_m = hs_m + m
            hs_b = hs_b + b
        res = hand_slap_residual(FS_SIM, len(hs_m), 0.0, 0.12 * np.max(np.abs(hs_m)))
        write_wav(d / "handslap.wav", to_output_rate(hs_m + res, FS_SIM, FS_OUT))
        write_wav(d / "handslap_blend.wav", to_output_rate(hs_b + 1.6 * res, FS_SIM, FS_OUT))
        gm, gb, cpu, total = groove(sim)
        write_wav(d / "groove_rockabilly.wav", gm)
        write_wav(d / "groove_rockabilly_blend.wav", gb)
        blind.append((core, "groove", str(d / "groove_rockabilly_blend.wav")))
        cpu_report[core] = {"groove_cpu_seconds": cpu, "groove_audio_seconds": total,
                            "rt_factor_python": cpu / total}
        print(f"{core}: groove rendered, python CPU {cpu:.1f}s for {total:.1f}s audio "
              f"(RT {cpu/total:.2f})", flush=True)

    rnd = random.Random(7)
    rnd.shuffle(blind)
    key = {f"clip_{i:02d}": {"core": c, "item": it, "file": f} for i, (c, it, f) in enumerate(blind)}
    bdir = out / "blind"
    bdir.mkdir(parents=True, exist_ok=True)
    import shutil
    for clip, v in key.items():
        shutil.copy(v["file"], bdir / f"{clip}.wav")
    (out / "blind_answer_key.json").write_text(json.dumps(key, indent=1))
    (out / "cpu.json").write_text(json.dumps(cpu_report, indent=1))
    print(f"wrote {out}")


if __name__ == "__main__":
    main()

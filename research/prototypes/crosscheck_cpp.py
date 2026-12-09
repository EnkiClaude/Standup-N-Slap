"""Cross-check the C++ hybrid string (ssn_render_string) against the Python prototype hybrid.

  python research/prototypes/crosscheck_cpp.py [path/to/ssn_render_string]

Both get the same string, excitation and setup; both outputs go through the same Python
mic model, so differences are differences of the string cores. Reports per case: 1/3-octave
spectrum error of the first 100 ms (dB RMS), contact duration / rebounds, click level,
fundamental T60 and pitch glide. Spectrum error counts 1/3-octave bands within 40 dB of
the loudest band of the reference. The C++ string runs at 96 kHz (1×) and at 48 kHz (2× inside).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

from common import STEEL, CoreOutput, StringSetup, pizz, slap_pull
from evaluate import fundamental_t60, glide_cents, slap_metrics
from render_suite import sim_hybrid

ROOT = Path(__file__).resolve().parents[2]
EXE = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "build-tests/tools/ssn_render_string"
STRINGS = {"E": 0, "A": 1, "D": 2, "G": 3}
DUR = 1.5


def cpp_hybrid(setup: StringSetup, exc, fs: float) -> CoreOutput:
    with tempfile.TemporaryDirectory() as d:
        out = Path(d) / "s.f32"
        subprocess.run([str(EXE), str(out), str(STRINGS[setup.string]), str(setup.semitones), "steel",
                        str(exc.position), str(exc.width), str(exc.release_time),
                        str(exc.amplitude_h), str(exc.amplitude_v), str(fs), str(DUR), "1.0"], check=True)
        x = np.fromfile(out, dtype=np.float32).reshape(-1, 3).astype(np.float64)
    return CoreOutput(fs=fs, bridge_v=x[:, 0], bridge_h=x[:, 1], collision=x[:, 2],
                      pickup_vel=np.zeros(len(x)))


def main() -> None:
    cases = []
    for s in STRINGS:
        cases.append((f"{s} open pizz", StringSetup(s, 0, STEEL), pizz(0.7)))
        cases.append((f"{s} open slap", StringSetup(s, 0, STEEL), slap_pull(0.8)))
    cases.append(("D +5 pizz", StringSetup("D", 5, STEEL), pizz(0.7)))
    cases.append(("A +7 slap", StringSetup("A", 7, STEEL), slap_pull(0.8)))

    print(f"{'case':14s} {'impl':10s} {'spec err':>8s} {'contact':>8s} {'reb':>4s} {'click':>6s} {'T60':>5s} {'glide':>6s}")
    worst = 0.0
    for name, setup, exc in cases:
        ref = sim_hybrid(setup, exc, DUR)
        mref = slap_metrics(ref, ref.fs)
        f0 = setup.f0 * np.sqrt(1 + setup.inharmonicity)
        rows = [("python", ref, mref)]
        for fs in (96000.0, 48000.0):
            o = cpp_hybrid(setup, exc, fs)
            rows.append((f"c++ {int(fs/1000)}k", o, slap_metrics(o, o.fs)))
        for impl, o, m in rows:
            nb = min(len(m["spec"]), len(mref["spec"]))
            a, b = m["spec"][:nb], mref["spec"][:nb]
            sel = b > b.max() - 40.0  # audible bands only: both are ~silent below that
            d = a[sel] - b[sel]
            err = float(np.sqrt(np.mean((d - np.median(d)) ** 2)))
            if impl != "python":
                worst = max(worst, err)
            print(f"{name:14s} {impl:10s} {err:8.1f} {m['contact_ms']:8.1f} {m['rebounds']:4d} "
                  f"{m['click_db_re_note']:6.1f} {fundamental_t60(o, f0):5.2f} {glide_cents(o, setup.f0):+6.1f}")
    print(f"worst C++ spectrum error vs Python: {worst:.1f} dB")


if __name__ == "__main__":
    main()

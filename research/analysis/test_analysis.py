"""Self-tests for the analysis scripts on synthetic signals with known
parameters. Run with:  python -m pytest research/analysis -q
"""
import os
import sys

import numpy as np
import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import common  # noqa: E402
import ltas  # noqa: E402
import partials  # noqa: E402
import pitch_glide  # noqa: E402
import synth_signals as S  # noqa: E402
import transients  # noqa: E402


# --------------------------------------------------------------------------
# common
# --------------------------------------------------------------------------

def test_note_names():
    assert common.note_name_to_midi("E1") == 28
    assert common.note_name_to_midi("As1") == 34
    assert common.note_name_to_midi("f#2") == 42
    assert common.note_name_to_midi("bb2") == 46
    assert common.note_name_to_midi("c2", octave_offset=-1) == 24
    assert abs(common.midi_to_hz(28) - 41.2034) < 1e-3


# --------------------------------------------------------------------------
# partials: f0, B, T60, two-stage
# --------------------------------------------------------------------------

@pytest.mark.parametrize("f0,B", [(41.2, 2e-4), (55.0, 5e-5), (73.4, 3e-4), (98.0, 1e-4)])
def test_f0_and_inharmonicity(f0, B):
    x, fs, tr = S.inharmonic_pluck(f0=f0, B=B, amp_rolloff=0.6)
    r = partials.analyze_partials(x, fs)
    assert abs(common.cents(r["f0"], f0)) < 0.5
    assert r["B"] == pytest.approx(B, rel=0.05)


def test_f0_no_octave_error_with_weak_fundamental():
    # fundamental 26 dB below partial 2 (typical radiated E string)
    x, fs, tr = S.inharmonic_pluck(f0=41.2, B=1e-4, amp_rolloff=0.0)
    x1, _, _ = S.inharmonic_pluck(f0=41.2, B=1e-4, n_partials=1, amp_rolloff=0.0)
    y = x - 0.95 * x1
    est = partials.estimate_f0(y, fs)
    assert abs(common.cents(est["f0"], 41.2)) < 20


def test_f0_hint_search():
    x, fs, _ = S.inharmonic_pluck(f0=55.0 * 2 ** (-40 / 1200), B=5e-5)  # 40 c flat
    est = partials.estimate_f0(x, fs, f0_hint=55.0)
    assert abs(common.cents(est["f0"], 55.0) + 40) < 3


@pytest.mark.parametrize("f0", [41.2, 98.0])
def test_per_partial_t60(f0):
    x, fs, tr = S.inharmonic_pluck(f0=f0, B=1e-4, T0=3.0, fc=300, p=1.5, amp_rolloff=0.5)
    r = partials.analyze_partials(x, fs)
    for n in (1, 2, 4, 8):
        d = r["decay"][n]
        assert d["t60"] == pytest.approx(tr["t60"][n], rel=0.05), n
        assert not d["two_stage"], n
    c = r["t60_curve"]
    assert c["T0"] == pytest.approx(3.0, rel=0.1)
    assert c["fc"] == pytest.approx(300, rel=0.15)
    assert c["p"] == pytest.approx(1.5, rel=0.15)


def test_two_stage_decay():
    x, fs, tr = S.inharmonic_pluck(f0=55.0, B=1e-4, amp_rolloff=0.5,
                                   two_stage=dict(frac_fast=0.95, t60_fast_scale=0.1))
    r = partials.analyze_partials(x, fs)
    for n in (1, 2, 4):
        d = r["decay"][n]
        assert d["two_stage"], n
        assert d["t60_slow"] == pytest.approx(tr["t60"][n], rel=0.1)
        # fast stage is short; window smoothing biases it long - allow 2x
        assert tr["t60"][n] * 0.1 * 0.7 < d["t60_fast"] < tr["t60"][n] * 0.1 * 2.0
        # knee: where fast component has fallen to the slow one (95/5 -> 25.6 dB)
        assert -35 < d["knee_db"] < -15
        assert 0.05 < d["knee_s"] < 0.4


def test_fit_decay_direct():
    t = np.linspace(0, 3, 300)
    y = -60 / 1.5 * t + np.random.default_rng(0).normal(0, 0.5, t.size)
    d = partials.fit_decay(t, y, noise_db=-200)
    assert d["t60"] == pytest.approx(1.5, rel=0.02)
    assert not d["two_stage"]
    # hinge: 0.3 s fast stage (T60 0.2 s) then slow (T60 4 s)
    y2 = np.where(t < 0.3, -300 * t, -90 - 15 * (t - 0.3))
    d2 = partials.fit_decay(t, y2, noise_db=-300)
    assert d2["two_stage"]
    assert d2["t60_fast"] == pytest.approx(0.2, rel=0.1)
    assert d2["t60_slow"] == pytest.approx(4.0, rel=0.1)
    assert d2["knee_s"] == pytest.approx(0.3, abs=0.02)


def test_inharmonicity_fit_exact():
    n = np.arange(1, 20)
    f = partials.partial_freq(n, 41.2, 3e-4)
    r = partials.fit_inharmonicity(n, f)
    assert r["f0"] == pytest.approx(41.2, rel=1e-6)
    assert r["B"] == pytest.approx(3e-4, rel=1e-4)


# --------------------------------------------------------------------------
# pitch glide
# --------------------------------------------------------------------------

@pytest.mark.parametrize("f0,gc,tau,two", [
    (41.2, 20.0, 0.10, None),
    (55.0, 15.0, 0.08, None),
    (98.0, 25.0, 0.15, None),
    (73.4, -10.0, 0.30, None),
    (41.2, 15.0, 0.10, dict(frac_fast=0.9, t60_fast_scale=0.15)),
])
def test_glide_recovery(f0, gc, tau, two):
    x, fs, _ = S.inharmonic_pluck(f0=f0, B=1e-4, glide_cents=gc, glide_tau=tau,
                                  amp_rolloff=0.6, two_stage=two)
    r = partials.analyze_partials(x, fs)
    g = pitch_glide.analyze_glide(x, fs, r["f0"], r["B"], r["onset_s"])
    assert g["significant"]
    assert g["glide_cents"] == pytest.approx(gc, abs=4.0)
    assert g["glide_tau_ms"] == pytest.approx(tau * 1e3, rel=0.3)


@pytest.mark.parametrize("f0", [41.2, 98.0])
def test_no_glide(f0):
    x, fs, _ = S.inharmonic_pluck(f0=f0, B=1e-4, amp_rolloff=0.6)
    r = partials.analyze_partials(x, fs)
    g = pitch_glide.analyze_glide(x, fs, r["f0"], r["B"], r["onset_s"])
    assert not g["significant"]
    assert abs(g["final_offset_cents"]) < 2


# --------------------------------------------------------------------------
# transients
# --------------------------------------------------------------------------

def test_onset():
    x, fs, tr = S.inharmonic_pluck(f0=55, pre_silence=0.137)
    assert transients.detect_onset(x, fs) == pytest.approx(0.137, abs=0.003)


def test_onsets_in_phrase():
    x, fs, _ = S.click_train(f0=55, click_rel_db=-60)
    seg = x[: int(0.6 * fs)].copy()
    seg[-int(0.02 * fs):] *= np.linspace(1, 0, int(0.02 * fs))  # no hard cut
    y = np.concatenate([seg, 0.5 * seg, x])
    ons = transients.detect_onsets(y, fs)
    assert len(ons) == 3
    for o, e in zip(ons, [0.05, 0.65, 1.25]):
        assert o == pytest.approx(e, abs=0.005)


@pytest.mark.parametrize("f0,n_hits,rel", [(55.0, 4, -10.0), (41.2, 3, -6.0), (98.0, 4, -14.0)])
def test_click_metrics(f0, n_hits, rel):
    x, fs, tr = S.click_train(f0=f0, n_hits=n_hits, click_rel_db=rel)
    r = transients.analyze_transient(x, fs, f0=f0)
    assert r["onset_s"] == pytest.approx(tr["onset"], abs=0.003)
    # pitched rattle repeats at the string period
    assert r["rattle_period_ratio"] == pytest.approx(1.0, abs=0.05)
    assert r["rattle_acf"] > 0.2
    # duration: within one period of the true rattle length
    assert abs(r["click_dur_ms"] - tr["click_dur"] * 1e3) < 1e3 / f0 + 2
    assert r["click_rel_db"] == pytest.approx(rel, abs=3.0)
    assert 2000 <= r["click_peak_hz"] <= 10000
    assert r["n_rebounds"] >= 2


def test_no_click_on_plain_note():
    x, fs, _ = S.click_train(f0=55, click_rel_db=-80)
    r = transients.analyze_transient(x, fs, f0=55)
    assert r["click_rel_db"] < -15


# --------------------------------------------------------------------------
# LTAS
# --------------------------------------------------------------------------

def test_ltas_white_noise_slope():
    fs = 48000
    x = np.random.default_rng(3).standard_normal(fs * 5)
    l = ltas.ltas(x, fs, frac=3, normalize=None)
    m = (l["fc"] >= 100) & (l["fc"] <= 10000)
    # white noise: +3 dB per octave in constant-percentage bands = 1 dB per 1/3 oct
    slope = np.polyfit(np.log2(l["fc"][m]), l["level_db"][m], 1)[0]
    assert slope == pytest.approx(3.0, abs=0.3)


def test_ltas_compare():
    fs = 44100
    x, _, _ = S.inharmonic_pluck(f0=55, fs=fs)
    a = ltas.ltas(x, fs, frac=3)
    b = ltas.ltas(0.3 * x, fs, frac=3)
    c = ltas.compare_ltas(a, b)
    assert c["rms_db"] < 1e-6 and c["within_3db"]
    # a gain-independent 6 dB shelf above 1 kHz is detected
    from scipy import signal
    sos = signal.butter(2, 1000, btype="high", fs=fs, output="sos")
    y = x + signal.sosfilt(sos, x)  # ~ +6 dB above 1 kHz
    d = ltas.compare_ltas(ltas.ltas(y, fs, frac=3), a)
    hi = d["fc"] > 2000
    lo = d["fc"] < 300
    assert np.mean(d["diff_db"][hi]) - np.mean(d["diff_db"][lo]) == pytest.approx(6.0, abs=1.5)
    assert not d["within_3db"]


def test_ltas_sixth_octave_bands():
    c3 = ltas.band_centres(3, 20, 20000)
    c6 = ltas.band_centres(6, 20, 20000)
    assert len(c6) == pytest.approx(2 * len(c3), abs=2)
    assert np.any(np.isclose(c3, 1000.0))

"""Core C — digital waveguide (Eco / fallback). Dual-rail (displacement waves) so
the string's shape exists in space and a fingerboard can be tested against it;
lumped collisions at a few points in the style of Rank & Kubin (ICASSP 1997):
when the displacement at a contact point goes below the barrier it is clamped to
the barrier by adding the same correction to both travelling waves.

Losses: one-pole low-pass + gain at the bridge termination (calibrated to the
fundamental's T60, as in the C++ Phase-0 core). Tuning: first-order allpass for
the fractional part. No dispersion and no tension modulation (by design: this is
the cheap core).
"""
from __future__ import annotations

import time

import numpy as np
from numba import njit

from common import (FINGERBOARD_END, CoreOutput, Excitation, StringSetup, force_pulse,
                    pluck_shape, release_lowpass, strike_profile)

PICKUP_X = 0.20


def _loop(setup: StringSetup, fs: float, t60_scale: float, detune_cents: float):
    """Loop = 2N delay + one-pole loss filter + allpass. The one-pole pole p and gain g are
    fitted so the per-period attenuation matches the target T60(f) at f0 AND at
    max(1 kHz, 8 f0), i.e. the same two-point fit the FDTD core uses."""
    f0 = setup.f0 * 2 ** (detune_cents / 1200)
    f2 = max(1000.0, 8 * setup.f0)
    A1 = 10 ** (-3 / (float(setup.t60(f0)) * t60_scale * f0))
    A2 = 10 ** (-3 / (float(setup.t60(f2)) * t60_scale * f0))

    def mag(p, f):
        w = 2 * np.pi * f / fs
        return (1 - p) / np.sqrt(1 - 2 * p * np.cos(w) + p * p)
    lo, hi = 0.0, 0.999
    for _ in range(60):                      # bisection on |H(f2)|/|H(f0)| = A2/A1
        p = 0.5 * (lo + hi)
        if mag(p, f2) / mag(p, f0) > A2 / A1:
            lo = p
        else:
            hi = p
    p = 0.5 * (lo + hi)
    w = 2 * np.pi * f0 / fs
    lp_delay = np.arctan2(p * np.sin(w), 1 - p * np.cos(w)) / w
    g = min(A1 / mag(p, f0), 0.99999)
    D = fs / f0 - lp_delay
    N = int(np.floor((D - 0.5) / 2))
    d = D - 2 * N
    c_ap = (1 - d) / (1 + d)
    return N, p, g, c_ap


@njit(cache=True)
def _run(n_samples, N, pv, gv, gv_mute, cv, ph, gh, gh_mute, ch, mute_at,
         rv, lv, rh, lh, cidx, cb, fext, fidx, fw, Z, k, T, hs, pick):
    out_v = np.zeros(n_samples); out_h = np.zeros(n_samples)
    out_c = np.zeros(n_samples); out_p = np.zeros(n_samples)
    lpv = 0.0; apxv = 0.0; apyv = 0.0
    lph = 0.0; apxh = 0.0; apyh = 0.0
    prev_pick = 0.0
    prev_bv = 0.0
    prev_bh = 0.0
    for n in range(n_samples):
        muted = n >= mute_at
        for pol in range(2):
            if pol == 0:
                r = rv; l = lv; p = pv; g = gv_mute if muted else gv; c = cv
            else:
                r = rh; l = lh; p = ph; g = gh_mute if muted else gh; c = ch
            # waves arriving at the terminations
            at_bridge = l[0]
            at_nut = r[N - 1]
            if pol == 0:
                out_v[n] = 2.0 * Z * (at_bridge - prev_bv) / k
                prev_bv = at_bridge
            else:
                out_h[n] = 2.0 * Z * (at_bridge - prev_bh) / k
                prev_bh = at_bridge
            # propagate: r moves towards the nut (index+1), l towards the bridge (index-1)
            for i in range(N - 1, 0, -1):
                r[i] = r[i - 1]
            for i in range(N - 1):
                l[i] = l[i + 1]
            l[N - 1] = -at_nut                                  # rigid, inverting nut/finger
            if pol == 0:
                lpv = (1 - p) * at_bridge + p * lpv
                v = g * lpv
                y = c * v + apxv - c * apyv
                apxv = v; apyv = y
                r[0] = -y                                       # lossy inverting bridge
            else:
                lph = (1 - p) * at_bridge + p * lph
                v = g * lph
                y = c * v + apxh - c * apyh
                apxh = v; apyh = y
                r[0] = -y
        # palm force (velocity injection F/(2Z) into each travelling wave)
        if fext[n] != 0.0:
            for j in range(fidx.shape[0]):
                dv = fext[n] * fw[j] / (2.0 * Z)
                rv[fidx[j]] += dv * k
                lv[fidx[j]] += dv * k
        # lumped collisions (vertical)
        fsum = 0.0
        for j in range(cidx.shape[0]):
            i = cidx[j]
            yv = rv[i] + lv[i]
            if yv < cb[j]:
                delta = cb[j] - yv
                rv[i] += 0.5 * delta
                lv[i] += 0.5 * delta
                fsum += 2.0 * Z * delta / k   # momentum change → force proxy
        out_c[n] = fsum
        pk = rv[pick] + lv[pick] + rh[pick] + lh[pick]
        out_p[n] = (pk - prev_pick) / k
        prev_pick = pk
    return out_v, out_h, out_c, out_p


def simulate(setup: StringSetup, exc: Excitation, duration: float, fs: float = 96000.0,
             n_contact: int = 4, collision: bool = True, **_) -> CoreOutput:
    Ls = setup.length
    k = 1.0 / fs
    m = setup.material
    Nv, pv, gv, cv = _loop(setup, fs, m.vertical_t60_scale, m.pol_detune_cents)
    Nh, ph, gh, ch = _loop(setup, fs, 1.0, 0.0)
    N = min(Nv, Nh)
    hs = Ls / N                      # spatial step of the rails
    x = (np.arange(N) + 0.5) * hs

    mute_g = lambda f0_t60: 10 ** (-3 / (exc.mute_t60 * setup.f0)) if exc.mute_after is not None else 1.0
    gv_mute = gv * mute_g(None); gh_mute = gh * mute_g(None)
    mute_at = int(exc.mute_after * fs) if exc.mute_after is not None else 1 << 62

    rv = np.zeros(N); lv = np.zeros(N); rh = np.zeros(N); lh = np.zeros(N)
    if exc.amplitude_h or exc.amplitude_v:
        xf = np.linspace(0, Ls, 3001)
        shape = pluck_shape(xf, Ls, exc.position, exc.width)
        M = N - 1
        mm = np.arange(1, M + 1)
        phi = np.sin(np.outer(mm, xf) * np.pi / Ls)
        coef = (2 / Ls) * np.trapezoid(phi * shape[None, :], xf, axis=1)
        coef *= release_lowpass(mm * setup.f0, exc.release_time)
        shp = coef @ np.sin(np.outer(mm, x) * np.pi / Ls)
        rv[:] = lv[:] = 0.5 * exc.amplitude_v * shp
        rh[:] = lh[:] = 0.5 * exc.amplitude_h * shp

    if collision:
        xs = np.linspace(FINGERBOARD_END + 0.03, Ls * 0.9, n_contact)
        xs = xs[xs < Ls * 0.95]
        cidx = np.clip(np.round(xs / hs - 0.5).astype(np.int64), 1, N - 2)
        cb = -setup.gap(xs)
    else:
        cidx = np.zeros(0, np.int64); cb = np.zeros(0)

    n = int(duration * fs)
    Z = np.sqrt(setup.tension * setup.linear_density)
    prof = strike_profile(x, exc.position, exc.width)
    fidx = np.nonzero(prof > 0)[0].astype(np.int64)
    fw = prof[fidx] / max(prof.sum(), 1e-12)
    fext = force_pulse(n, fs, -exc.force_peak, exc.force_duration) if exc.force_peak else np.zeros(n)
    pick = int(np.clip(round((PICKUP_X if PICKUP_X < Ls else Ls / 2) / hs), 1, N - 2))

    t0 = time.perf_counter()
    ov, oh, oc, op = _run(n, N, pv, gv, gv_mute, cv, ph, gh, gh_mute, ch, mute_at,
                          rv, lv, rh, lh, cidx, cb, fext, fidx, fw, Z, k, setup.tension, hs, pick)
    dt = time.perf_counter() - t0
    return CoreOutput(fs=fs, bridge_v=ov, bridge_h=oh, collision=oc, pickup_vel=op, seconds_cpu=dt)

"""Core B — finite-difference stiff string, two polarisations, distributed
fingerboard barrier with a pointwise IEQ collision update, Kirchhoff–Carrier
tension modulation. See docs/PLAN.md §3.1.

Scheme (Bilbao, Numerical Sound Synthesis ch. 7; collision as in Bilbao et al.
DAFx-24 / Ducceschi et al. JASA 2021):
  ρA δtt u = T(1+ΔT/T) δxx u − EI δxxxx u − 2ρAσ0 δt· u + 2ρAσ1 δt− δxx u + f_c + f_ext
Simply supported at the bridge (x=0) and at the stopping finger / nut (x=Ls).
Because the collision force at grid point l only enters u_l's update, the IEQ
update is pointwise: no linear solve at all.

Loss is two-parameter (σ0, σ1), fitted to T60 at f0 and at 1 kHz: less flexible
than the modal core's arbitrary T60(f) — one of the trade-offs measured in Phase 1.
"""
from __future__ import annotations

import time

import numpy as np
from numba import njit

from common import (FINGERBOARD_END, CoreOutput, Excitation, StringSetup, force_pulse,
                    pluck_shape, release_lowpass, strike_profile)

PICKUP_X = 0.20


def _loss_params(setup: StringSetup, kappa: float, c: float, vertical: bool) -> tuple[float, float]:
    f1, f2 = setup.f0, max(1000.0, 8 * setup.f0)
    s1 = 6.91 / float(setup.t60(f1, vertical))
    s2 = 6.91 / float(setup.t60(f2, vertical))

    def xi(f):
        w = 2 * np.pi * f
        if kappa < 1e-12:
            return (w / c) ** 2
        return (-c * c + np.sqrt(c ** 4 + 4 * kappa ** 2 * w ** 2)) / (2 * kappa ** 2)

    sig1 = max((s2 - s1) / (xi(f2) - xi(f1)), 0.0)
    sig0 = max(s1 - sig1 * xi(f1), 0.0)
    return sig0, sig1


def _shape_on_grid(x: np.ndarray, Ls: float, exc: Excitation, f_modes: np.ndarray,
                   shape: np.ndarray) -> np.ndarray:
    """Apply the finger-release low-pass by going through the sine series."""
    M = len(f_modes)
    m = np.arange(1, M + 1)
    phi = np.sin(np.outer(m, x) * np.pi / Ls)
    coef = (2.0 / Ls) * np.trapezoid(phi * shape[None, :], x, axis=1)
    coef *= release_lowpass(f_modes, exc.release_time)
    return coef @ phi


@njit(cache=True)
def _run(n_samples, N, h, k, lam2, mu2, s0v, s1v, s0h, s1h, s0_mute, mute_at,
         uv, uv1, uh, uh1, rhoA, T, EA, Ls, coll_mask, b, Kd, alpha,
         fext, fext_prof, pick_idx, use_collision, use_tm):
    out_v = np.zeros(n_samples)
    out_h = np.zeros(n_samples)
    out_c = np.zeros(n_samples)
    out_p = np.zeros(n_samples)
    uvn = np.zeros(N + 1)
    uhn = np.zeros(N + 1)
    psi = np.zeros(N + 1)
    eta_prev = np.zeros(N + 1)
    for l in range(N + 1):
        eta_prev[l] = b[l] - uv1[l]
    c_g = np.sqrt(Kd * (alpha + 1.0) / 2.0)
    for l in range(N + 1):
        e = b[l] - uv[l]
        if coll_mask[l] and e > 0.0:
            psi[l] = np.sqrt(2.0 * Kd / (alpha + 1.0) * e ** (alpha + 1.0))
    for n in range(n_samples):
        tm = 0.0
        if use_tm:
            acc = 0.0
            for l in range(N):
                dv = uv[l + 1] - uv[l]
                dh = uh[l + 1] - uh[l]
                acc += dv * dv + dh * dh
            tm = EA / (2.0 * T * Ls) * acc / h
        lt = lam2 * (1.0 + tm)
        muted = n >= mute_at
        for pol in range(2):
            if pol == 0:
                u = uv; u1 = uv1; un = uvn
                s0 = s0v + (s0_mute if muted else 0.0); s1 = s1v
            else:
                u = uh; u1 = uh1; un = uhn
                s0 = s0h + (s0_mute if muted else 0.0); s1 = s1h
            a = 1.0 + s0 * k
            c1 = 2.0 * s1 * k / (h * h)
            for l in range(1, N):
                dxx = u[l + 1] - 2.0 * u[l] + u[l - 1]
                dxx1 = u1[l + 1] - 2.0 * u1[l] + u1[l - 1]
                um2 = u[l - 2] if l >= 2 else -u[1]
                up2 = u[l + 2] if l <= N - 2 else -u[N - 1]
                dxxxx = up2 - 4.0 * u[l + 1] + 6.0 * u[l] - 4.0 * u[l - 1] + um2
                val = (2.0 * u[l] - (1.0 - s0 * k) * u1[l] + lt * dxx - mu2 * dxxxx
                       + c1 * (dxx - dxx1))
                if pol == 0:
                    val += k * k / rhoA * fext[n] * fext_prof[l]
                un[l] = val / a
            un[0] = 0.0
            un[N] = 0.0
        # pointwise IEQ collision on the vertical polarisation
        fsum = 0.0
        if use_collision:
            beta = k * k / (rhoA * (1.0 + (s0v + (s0_mute if muted else 0.0)) * k))
            for l in range(1, N):
                if not coll_mask[l]:
                    continue
                e = b[l] - uv[l]
                if e > 0.0:
                    g = c_g * e ** ((alpha - 1.0) / 2.0)
                else:
                    g = 0.0
                if g == 0.0 and psi[l] == 0.0:
                    eta_prev[l] = e
                    continue
                d = 0.25 * g * g
                unew = (uvn[l] + beta * (g * psi[l] + d * (b[l] - eta_prev[l]))) / (1.0 + beta * d)
                eta_next = b[l] - unew
                f = g * psi[l] + d * (eta_next - eta_prev[l])
                psi[l] += 0.5 * g * (eta_next - eta_prev[l])
                if (eta_next < 0.0 and e < 0.0) or psi[l] < 0.0:
                    psi[l] = 0.0
                uvn[l] = unew
                fsum += f * h
                eta_prev[l] = e
        out_v[n] = T * uvn[1] / h
        out_h[n] = T * uhn[1] / h
        out_c[n] = fsum
        out_p[n] = ((uvn[pick_idx] - uv[pick_idx]) + (uhn[pick_idx] - uh[pick_idx])) / k
        for l in range(N + 1):
            uv1[l] = uv[l]; uv[l] = uvn[l]
            uh1[l] = uh[l]; uh[l] = uhn[l]
    return out_v, out_h, out_c, out_p


def simulate(setup: StringSetup, exc: Excitation, duration: float, fs: float = 96000.0,
             f_max: float = 12000.0, collision: bool = True, tension_modulation: bool = True,
             contact_stiffness_scale: float = 1.0) -> CoreOutput:
    Ls = setup.length
    c = setup.wave_speed
    T = setup.tension
    rhoA = setup.linear_density
    B = setup.inharmonicity
    k = 1.0 / fs
    kappa = np.sqrt(B) * c * Ls / np.pi  # from B = κ²π² / (c² Ls²)

    s0v, s1v = _loss_params(setup, kappa, c, vertical=True)
    s0h, s1h = _loss_params(setup, kappa, c, vertical=False)
    s1max = max(s1v, s1h)
    a_ = c * c * k * k + 4 * s1max * k
    h_min = np.sqrt((a_ + np.sqrt(a_ * a_ + 16 * kappa * kappa * k * k)) / 2)
    lam_target = min(1.0, np.sin(np.pi * min(f_max, 0.45 * fs) / fs))
    # 15 % margin over the linear stability limit: tension modulation raises the
    # effective wave speed by a few percent on hard plucks.
    h = max(1.15 * h_min, c * k / lam_target)
    N = int(np.floor(Ls / h))
    h = Ls / N
    lam2 = (c * k / h) ** 2
    mu2 = (kappa * k / h / h) ** 2

    x = np.linspace(0, Ls, N + 1)
    mm = np.arange(1, N)
    f_modes = mm * c / (2 * Ls) * np.sqrt(1 + B * mm * mm)

    uv = np.zeros(N + 1); uh = np.zeros(N + 1)
    if exc.amplitude_h or exc.amplitude_v:
        xf = np.linspace(0, Ls, 3001)
        shape_f = pluck_shape(xf, Ls, exc.position, exc.width)
        shp = _shape_on_grid(xf, Ls, exc, f_modes, shape_f)
        shp = np.interp(x, xf, shp)
        shp[0] = shp[-1] = 0
        uv = exc.amplitude_v * shp
        uh = exc.amplitude_h * shp
    uv1 = uv.copy(); uh1 = uh.copy()
    if exc.velocity_v:
        uv1 = uv - k * exc.velocity_v * strike_profile(x, exc.position, exc.width)

    coll_mask = (x >= FINGERBOARD_END) & (x < Ls * 0.995) if collision else np.zeros(N + 1, bool)
    gaps = setup.gap(x)
    b = np.where(np.isfinite(gaps), -gaps, -1.0)
    Kd = setup.material.collision_stiffness * contact_stiffness_scale
    alpha = setup.material.collision_alpha

    n = int(duration * fs)
    prof = strike_profile(x, exc.position, exc.width)
    if prof.sum() > 0:
        prof = prof / (prof.sum() * h)  # ∫ prof dx = 1 → force density = F · prof
    fext = force_pulse(n, fs, -exc.force_peak, exc.force_duration) if exc.force_peak else np.zeros(n)
    s0_mute = 6.91 / exc.mute_t60 if exc.mute_after is not None else 0.0
    mute_at = int(exc.mute_after * fs) if exc.mute_after is not None else 1 << 62
    pick_idx = int(round((PICKUP_X if PICKUP_X < Ls else Ls / 2) / h))

    t0 = time.perf_counter()
    ov, oh, oc, op = _run(n, N, h, k, lam2, mu2, s0v, s1v, s0h, s1h, s0_mute, mute_at,
                          uv, uv1, uh, uh1, rhoA, T, setup.axial_stiffness, Ls,
                          coll_mask, b, Kd, setup.material.collision_alpha, fext, prof,
                          pick_idx, bool(np.any(coll_mask)), bool(tension_modulation))
    dt = time.perf_counter() - t0
    out = CoreOutput(fs=fs, bridge_v=ov, bridge_h=oh, collision=oc, pickup_vel=op, seconds_cpu=dt)
    out.grid_points = N  # type: ignore[attr-defined]
    return out

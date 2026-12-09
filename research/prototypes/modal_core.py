"""Core A — modal string, two polarisations, distributed fingerboard sampled at K
contact points, non-iterative IEQ collision update, Kirchhoff–Carrier tension
modulation. See docs/PLAN.md §3.1.

Modal equation per polarisation (φ_m = sin(mπx/Ls), ∫φ_m² = Ls/2):
    q_m'' + 2σ_m q_m' + ω_m² (1 + ΔT/T) q_m = (2/(μ Ls)) Σ_k φ_m(x_k) F_k
Time stepping: exact damped-oscillator two-step recursion for the linear part,
explicit tension-modulation term, and for the contacts the IEQ scheme
(Ducceschi/Bilbao et al.; DAFx-24 "Real-time guitar synthesis") in half-step form:
    ψ^{n+1/2} = ψ^{n-1/2} + (g^n/2)(η^{n+1} − η^{n-1}),   F^n = g^n (ψ^{n+1/2}+ψ^{n-1/2})/2
which makes the update linear in q^{n+1}; with K contact points this is a K×K
solve, and only while some point can be in contact.
"""
from __future__ import annotations

import time

import numpy as np
from numba import njit

from common import (CoreOutput, Excitation, StringSetup, force_pulse, pluck_shape,
                    release_lowpass, strike_profile)

PICKUP_X = 0.20  # magnetic pickup near the end of the fingerboard (m from bridge)


def _project(shape: np.ndarray, xg: np.ndarray, Ls: float, m: np.ndarray) -> np.ndarray:
    phi = np.sin(np.outer(m, xg) * np.pi / Ls)
    return (2.0 / Ls) * np.trapezoid(phi * shape[None, :], xg, axis=1)


@njit(cache=True, fastmath=False)
def _run(n_samples, a1v, a2v, a1h, a2h, a1v_m, a2v_m, a1h_m, a2h_m, mute_at,
         tm_w, tm_lin, cf, J, b, Kc, alpha, qv, qv1, qh, qh1, bridge_w, pick_w, fs,
         use_collision, use_tm, fext, fext_w):
    M = qv.shape[0]
    K = J.shape[0]
    out_v = np.zeros(n_samples)
    out_h = np.zeros(n_samples)
    out_c = np.zeros(n_samples)
    out_p = np.zeros(n_samples)
    psi = np.zeros(K)
    eta_prev = np.zeros(K)
    eta_cur = np.zeros(K)
    min_gap = 1e9
    for k in range(K):
        if -b[k] < min_gap:
            min_gap = -b[k]
    # eta at n = 0 and n = -1
    for k in range(K):
        s0 = 0.0
        s1 = 0.0
        for m in range(M):
            s0 += J[k, m] * qv[m]
            s1 += J[k, m] * qv1[m]
        eta_cur[k] = b[k] - s0
        eta_prev[k] = b[k] - s1
        e = max(eta_cur[k], 0.0)
        psi[k] = np.sqrt(2.0 * Kc / (alpha + 1.0) * e ** (alpha + 1.0))
    W = cf * (J @ J.T)
    c_g = np.sqrt(Kc * (alpha + 1.0) / 2.0)
    qv_new = np.zeros(M)
    qh_new = np.zeros(M)
    g = np.zeros(K)
    eta_track_valid = True
    for n in range(n_samples):
        muted = n >= mute_at
        # --- tension modulation (both polarisations raise the tension)
        tm = 0.0
        if use_tm:
            for m in range(M):
                tm += tm_w[m] * (qv[m] * qv[m] + qh[m] * qh[m])
        # --- free (linear) update
        for m in range(M):
            if muted:
                av1 = a1v_m[m]; av2 = a2v_m[m]; ah1 = a1h_m[m]; ah2 = a2h_m[m]
            else:
                av1 = a1v[m]; av2 = a2v[m]; ah1 = a1h[m]; ah2 = a2h[m]
            extra = tm_lin[m] * tm
            qv_new[m] = av1 * qv[m] - av2 * qv1[m] - extra * qv[m] - cf * fext_w[m] * fext[n]
            qh_new[m] = ah1 * qh[m] - ah2 * qh1[m] - extra * qh[m]
        # --- collision (vertical polarisation only)
        fsum = 0.0
        if use_collision and K > 0:
            bound = 0.0
            for m in range(M):
                bound += abs(qv[m]) + abs(qv_new[m])
            psi_active = False
            for k in range(K):
                if psi[k] > 0.0:
                    psi_active = True
            if bound >= min_gap or psi_active:
                if not eta_track_valid:
                    for k in range(K):
                        s1 = 0.0
                        for m in range(M):
                            s1 += J[k, m] * qv1[m]
                        eta_prev[k] = b[k] - s1
                # current eta and g
                any_g = False
                for k in range(K):
                    s0 = 0.0
                    for m in range(M):
                        s0 += J[k, m] * qv[m]
                    eta_cur[k] = b[k] - s0
                    e = eta_cur[k]
                    if e > 0.0:
                        g[k] = c_g * e ** ((alpha - 1.0) / 2.0)
                        any_g = True
                    else:
                        g[k] = 0.0
                if any_g or psi_active:
                    # v = g ψ + (g²/4)(b − η^{n-1});  D = g²/4
                    rhs = np.zeros(K)
                    vvec = np.zeros(K)
                    Jqf = np.zeros(K)
                    for k in range(K):
                        s = 0.0
                        for m in range(M):
                            s += J[k, m] * qv_new[m]
                        Jqf[k] = s
                        vvec[k] = g[k] * psi[k] + 0.25 * g[k] * g[k] * (b[k] - eta_prev[k])
                    A = np.eye(K)
                    for i in range(K):
                        for j in range(K):
                            A[i, j] += W[i, j] * 0.25 * g[j] * g[j]
                    for i in range(K):
                        s = Jqf[i]
                        for j in range(K):
                            s += W[i, j] * vvec[j]
                        rhs[i] = s
                    r = np.linalg.solve(A, rhs)
                    for k in range(K):
                        fk = vvec[k] - 0.25 * g[k] * g[k] * r[k]
                        eta_next = b[k] - r[k]
                        psi[k] = psi[k] + 0.5 * g[k] * (eta_next - eta_prev[k])
                        if eta_next < 0.0 and eta_cur[k] < 0.0:
                            psi[k] = 0.0  # contact over: drop residual energy variable
                        if psi[k] < 0.0:
                            psi[k] = 0.0
                        fsum += fk
                        if fk != 0.0:
                            for m in range(M):
                                qv_new[m] += cf * J[k, m] * fk
                    # η^{n} becomes η^{n-1} for the next step
                    for k in range(K):
                        eta_prev[k] = eta_cur[k]
                    eta_track_valid = True
                else:
                    for k in range(K):
                        eta_prev[k] = eta_cur[k]
                    eta_track_valid = True
            else:
                eta_track_valid = False
        # --- outputs
        sv = 0.0
        sh = 0.0
        sp = 0.0
        for m in range(M):
            sv += bridge_w[m] * qv_new[m]
            sh += bridge_w[m] * qh_new[m]
            sp += pick_w[m] * ((qv_new[m] - qv[m]) + (qh_new[m] - qh[m]))
        out_v[n] = sv
        out_h[n] = sh
        out_c[n] = fsum
        out_p[n] = sp * fs
        for m in range(M):
            qv1[m] = qv[m]
            qv[m] = qv_new[m]
            qh1[m] = qh[m]
            qh[m] = qh_new[m]
    return out_v, out_h, out_c, out_p


def simulate(setup: StringSetup, exc: Excitation, duration: float, fs: float = 96000.0,
             f_max: float = 12000.0, n_contact: int = 16, collision: bool = True,
             tension_modulation: bool = True, contact_stiffness_scale: float = 1.0) -> CoreOutput:
    Ls = setup.length
    c = setup.wave_speed
    mu = setup.linear_density
    T = setup.tension
    B = setup.inharmonicity
    k = 1.0 / fs

    f_lim = min(f_max, 0.45 * fs)
    M = int(np.floor(f_lim / (c / (2 * Ls))))
    while M > 1 and (M * c / (2 * Ls)) * np.sqrt(1 + B * M * M) > f_lim:
        M -= 1
    m = np.arange(1, M + 1, dtype=float)
    f_lin = m * c / (2 * Ls)
    f_h = f_lin * np.sqrt(1 + B * m * m)
    f_v = f_h * 2 ** (setup.material.pol_detune_cents / 1200.0)

    def coeffs(f, t60_extra=None, vertical=False):
        sig = 6.91 / setup.t60(f, vertical=vertical)
        if t60_extra is not None:
            sig = sig + 6.91 / t60_extra
        w = 2 * np.pi * f
        return 2 * np.exp(-sig * k) * np.cos(w * k), np.exp(-2 * sig * k)

    a1v, a2v = coeffs(f_v, vertical=True)
    a1h, a2h = coeffs(f_h)
    if exc.mute_after is not None:
        a1v_m, a2v_m = coeffs(f_v, exc.mute_t60, vertical=True)
        a1h_m, a2h_m = coeffs(f_h, exc.mute_t60)
        mute_at = int(exc.mute_after * fs)
    else:
        a1v_m, a2v_m, a1h_m, a2h_m = a1v, a2v, a1h, a2h
        mute_at = 1 << 62

    # Tension modulation: ΔT/T = EA/(4T) Σ (mπ/Ls)² (qv² + qh²); term k² ω_lin² (ΔT/T) q.
    tm_w = setup.axial_stiffness / (4 * T) * (m * np.pi / Ls) ** 2
    tm_lin = (k * 2 * np.pi * f_lin) ** 2
    cf = k * k * 2.0 / (mu * Ls)

    # Contact points over the fingerboard part of the vibrating length.
    from common import FINGERBOARD_END
    x0, x1 = FINGERBOARD_END, Ls * 0.995
    if collision and x1 > x0 + 0.01:
        xk = np.linspace(x0, x1, n_contact)
        hc = (x1 - x0) / max(n_contact - 1, 1)
        J = np.sin(np.outer(xk, m) * np.pi / Ls)
        b = -setup.gap(xk)
    else:
        xk = np.zeros(0)
        hc = 0.0
        J = np.zeros((0, M))
        b = np.zeros(0)
    Kc = setup.material.collision_stiffness * contact_stiffness_scale * max(hc, 1e-6)
    alpha = setup.material.collision_alpha

    # Initial conditions.
    xg = np.linspace(0, Ls, 3001)
    lp = release_lowpass(f_h, exc.release_time)
    qv = np.zeros(M)
    qh = np.zeros(M)
    qv1 = np.zeros(M)
    qh1 = np.zeros(M)
    if exc.amplitude_h or exc.amplitude_v:
        proj = _project(pluck_shape(xg, Ls, exc.position, exc.width), xg, Ls, m) * lp
        qh[:] = exc.amplitude_h * proj
        qv[:] = exc.amplitude_v * proj
        qh1[:] = qh
        qv1[:] = qv
    if exc.velocity_v:
        vel = _project(strike_profile(xg, exc.position, exc.width), xg, Ls, m) * lp * exc.velocity_v
        qv1[:] = qv - k * vel

    bridge_w = T * m * np.pi / Ls
    xp = PICKUP_X if PICKUP_X < Ls else 0.5 * Ls
    pick_w = np.sin(m * np.pi * xp / Ls)

    n = int(duration * fs)
    # External palm force (pushes towards the board = negative v), distributed over the
    # strike profile; generalized force weight Σ φ_m(x) p(x) dx with ∫p = 1.
    prof = strike_profile(xg, exc.position, exc.width)
    if prof.sum() > 0:
        prof = prof / np.trapezoid(prof, xg)
    fext_w = np.trapezoid(np.sin(np.outer(m, xg) * np.pi / Ls) * prof[None, :], xg, axis=1)
    fext = force_pulse(n, fs, exc.force_peak, exc.force_duration) if exc.force_peak else np.zeros(n)
    t0 = time.perf_counter()
    ov, oh, oc, op = _run(n, a1v, a2v, a1h, a2h, a1v_m, a2v_m, a1h_m, a2h_m, mute_at,
                          tm_w, tm_lin, cf, np.ascontiguousarray(J), b, Kc, alpha,
                          qv, qv1, qh, qh1, bridge_w, pick_w, fs,
                          bool(collision and J.shape[0] > 0), bool(tension_modulation),
                          fext, fext_w)
    dt = time.perf_counter() - t0
    return CoreOutput(fs=fs, bridge_v=ov, bridge_h=oh, collision=oc, pickup_vel=op, seconds_cpu=dt)

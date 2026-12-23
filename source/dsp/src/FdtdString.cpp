// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/FdtdString.h"
#include "ssn/Simd.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace ssn
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kPickupX = 0.20f;
    constexpr double kMaxFreq = 12000.0;
    constexpr double kStabilityMargin = 1.15; // the exact limit is unstable with the barrier (Phase 1)

    double minGridSpacing (double c, double kappa, double k, double sigma1)
    {
        const double a = c * c * k * k + 4.0 * sigma1 * k;
        return std::sqrt ((a + std::sqrt (a * a + 16.0 * kappa * kappa * k * k)) / 2.0);
    }
}

void FdtdString::prepare (double fs) noexcept
{
    hostRate = fs;
    os = fs < 70000.0 ? 2 : 1;
    simRate = fs * os;
    k = (float) (1.0 / simRate);
    decim.prepare (os);
    N = 0;
    reset();
    configure (setup, false);
}

void FdtdString::reset() noexcept
{
    bufA.fill (0.0f);
    bufB.fill (0.0f);
    bufC.fill (0.0f);
    psi.fill (0.0f);
    u = bufA.data() + G;
    v = bufB.data() + G;
    vn = bufC.data() + G;
    decim.reset();
    outBridge = outContact = outPickup = tensionTerm = 0.0f;
    active = psiActive = false;
    quietSamples = 0;
}

void FdtdString::configure (const StringSetup& s, bool glide) noexcept
{
    setup = s;
    const auto* mat = s.material;
    const double L = s.length();
    const double detune = std::pow (2.0, mat->polDetuneCents / 1200.0);
    const double c = s.waveSpeed() * detune;
    const double B = s.inharmonicity();
    const double kappa = std::sqrt (B) * c * L / kPi;
    const double kd = 1.0 / simRate;

    tension = s.tension();
    rhoA = (float) (tension / (c * c));

    // Loss: σ(ω) = σ0 + σ1 ξ(ω), ξ = wavenumber², fitted at f0 and max(1 kHz, 8 f0).
    auto xi = [&] (double f) {
        const double w = 2.0 * kPi * f;
        if (kappa < 1e-9)
            return w * w / (c * c);
        return (-c * c + std::sqrt (c * c * c * c + 4.0 * kappa * kappa * w * w)) / (2.0 * kappa * kappa);
    };
    const double f1 = s.f0(), f2 = std::max (1000.0, 8.0 * f1);
    const double sg1 = 6.9078 / mat->t60 ((float) f1, true) + s.stopDamping ((float) f1);
    const double sg2 = 6.9078 / mat->t60 ((float) f2, true) + s.stopDamping ((float) f2);
    double s1 = std::max (0.0, (sg2 - sg1) / (xi (f2) - xi (f1)));
    double s0 = std::max (0.0, sg1 - s1 * xi (f1));
    sigma0 = (float) s0;
    sigma1 = (float) s1;

    // Grid: coarse enough to be stable with margin, fine enough to carry partials to ~12 kHz.
    const double fMax = std::min (kMaxFreq, 0.45 * simRate);
    const double lamTarget = std::sin (kPi * fMax / simRate);
    const double hMin = kStabilityMargin * minGridSpacing (c * std::sqrt (1.0 + kMaxTensionFactor), kappa, kd, s1);
    const int oldN = N;
    int newN;
    if (glide && oldN > 0 && L / oldN >= hMin)
        newN = oldN; // keep the grid: state maps 1:1 and the pitch slides smoothly
    else
        newN = (int) std::floor (L / std::max (hMin, c * kd / lamTarget));
    newN = std::clamp (newN, 4, kMaxPoints);

    length = (float) L;
    h = (float) (L / newN);
    lam2 = (float) (c * c * kd * kd / ((double) h * h));
    mu2 = (float) (kappa * kappa * kd * kd / ((double) h * h * h * h));
    if (newN != oldN)
    {
        N = newN;
        regrid (oldN);
    }
    computeCoefficients();
    computeBarrier();
    updateExternalRange();
    updateTouchRange();
    pickIdx = std::clamp ((int) std::lround (std::min (kPickupX, 0.5f * length) / h), 1, N - 1);
    baseH = h;
    baseLength = length;
    baseLam2 = lam2;
    baseMu2 = mu2;
    // retune() may spend part of the stability margin: an upward bend of kRetuneSemitones
    // (2.9 %) leaves 1.15 / 1.029 ≈ 1.12. Otherwise every bend on a grid at the limit would be
    // resampled (lossy) and the sound would decay faster with vibrato.
    hStable = (float) (hMin * std::exp2 (-kRetuneSemitones / 12.0));
}

bool FdtdString::retune (float ratio) noexcept
{
    if (N <= 0 || ratio <= 0.0f)
        return false;
    const float hNew = baseH / ratio;
    if (hNew < hStable)
        return false;
    const float r2 = ratio * ratio;
    h = hNew;
    length = baseLength / ratio;
    lam2 = baseLam2 * r2;
    mu2 = baseMu2 * r2 * r2;
    computeCoefficients();
    updateExternalRange();
    updateTouchRange();
    pickIdx = std::clamp ((int) std::lround (std::min (kPickupX, 0.5f * length) / h), 1, N - 1);
    return true;
}

void FdtdString::computeCoefficients() noexcept
{
    const float sk = (sigma0 + muteSigma) * k;
    c1 = 1.0f - sk;
    inv0 = 1.0f / (1.0f + sk);
    s1c = 2.0f * sigma1 * k / (h * h);
    forceScale = k * k / rhoA;
    tmScale = setup.axialStiffness() / (2.0f * tension * length * h);
    bridgeScale = tension / h;
    const auto* mat = setup.material;
    alpha = mat->collisionAlpha;
    kContact = mat->collisionStiffness * std::max (setup.contactStiffnessScale, 0.01f);
    gScale = std::sqrt (kContact * (alpha + 1.0f) / 2.0f);
    gExp = (alpha - 1.0f) / 2.0f;
    gammaContact = k * std::max (setup.contactDamping, 0.0f) / (2.0f * rhoA);
}

void FdtdString::computeBarrier() noexcept
{
    contactStart = N; // empty
    // The last 0.5 % before the nut / finger is left out: the string is pinned there anyway.
    contactEnd = std::min (N - 1, (int) std::floor (0.995f * (float) N));
    for (int i = 1; i < N; ++i)
    {
        const float g = i <= contactEnd ? setup.gap ((float) i * h) : -1.0f;
        if (g >= 0.0f)
        {
            if (contactStart == N)
                contactStart = i;
            barrier[(size_t) (i + G)] = -g;
        }
        else
            barrier[(size_t) (i + G)] = -1.0f; // unreachable
    }
    // Contact state outside the new region is meaningless.
    for (int i = 0; i < contactStart; ++i)
        psi[(size_t) (i + G)] = 0.0f;
}

void FdtdString::regrid (int oldN) noexcept
{
    if (oldN <= 0 || ! active)
    {
        bufA.fill (0.0f);
        bufB.fill (0.0f);
        bufC.fill (0.0f);
        psi.fill (0.0f);
        return;
    }
    // Resample u and v on normalised position (keeps the mode shapes).
    for (float* buf : { u, v })
    {
        for (int i = 0; i <= oldN; ++i)
            tmp[(size_t) i] = buf[i];
        for (int i = 0; i <= N; ++i)
        {
            const float pos = (float) i * (float) oldN / (float) N;
            const int j = std::min ((int) pos, oldN - 1);
            const float fr = pos - (float) j;
            buf[i] = tmp[(size_t) j] + fr * (tmp[(size_t) j + 1] - tmp[(size_t) j]);
        }
        buf[0] = buf[N] = 0.0f;
        buf[-1] = -buf[1];
        buf[N + 1] = -buf[N - 1];
        for (int i = N + 2; i <= kMaxPoints; ++i)
            buf[i] = 0.0f;
    }
    psi.fill (0.0f);
    psiActive = false;
}

void FdtdString::setMuteDamping (float s) noexcept
{
    if (s == muteSigma)
        return;
    muteSigma = s;
    computeCoefficients();
}

void FdtdString::setExternalForce (float position, float width, float newtons) noexcept
{
    extForce = newtons;
    if (newtons != 0.0f)
        active = true;
    if (position != extPos || width != extWidth)
    {
        extPos = position;
        extWidth = width;
        updateExternalRange();
    }
}

void FdtdString::updateExternalRange() noexcept
{
    if (N <= 0)
        return;
    const float a = std::clamp (extPos - 0.5f * extWidth, 0.0f, length);
    const float b = std::clamp (extPos + 0.5f * extWidth, 0.0f, length);
    extStart = std::clamp ((int) std::ceil (a / h), 1, N - 1);
    extEnd = std::clamp ((int) std::floor (b / h), extStart, N - 1);
}

void FdtdString::setTouch (float position, float width, float resistance) noexcept
{
    resistance = std::max (resistance, 0.0f);
    if (resistance == touchR && position == touchPos && width == touchWidth)
        return;
    touchR = resistance;
    touchPos = position;
    touchWidth = std::max (width, 1.0e-4f);
    updateTouchRange();
}

void FdtdString::updateTouchRange() noexcept
{
    if (N <= 0 || touchR <= 0.0f)
    {
        touchEnd = -1;
        return;
    }
    const float a = std::clamp (touchPos - 0.5f * touchWidth, 0.0f, length);
    const float b = std::clamp (touchPos + 0.5f * touchWidth, 0.0f, length);
    touchStart = std::clamp ((int) std::ceil (a / h), 1, N - 1);
    touchEnd = std::clamp ((int) std::floor (b / h), touchStart, N - 1);
    // r = R / (covered length) per unit length; the scheme's loss term is 2ρAσ u_t, so
    // σ_loc = r / (2ρA) and the centred update adds σ_loc k on each touched point.
    const float covered = (float) (touchEnd - touchStart + 1) * h;
    touchBg = k * (touchR / covered) / (2.0f * rhoA);
}

float FdtdString::staticBridgeForce() const noexcept
{
    return bridgeScale * u[1];
}

void FdtdString::pluck (const PluckParams& p, float gainScale) noexcept
{
    const float amp = p.amplitude * p.verticalFraction * gainScale;
    const float staticBefore = staticBridgeForce();
    for (int i = 0; i <= N; ++i)
    {
        u[i] *= p.retain;
        v[i] *= p.retain;
    }
    if (amp != 0.0f)
    {
        // Sum of the modal pluck shape (finger width + release smoothing included), sines by recurrence.
        const double c = setup.waveSpeed();
        const double B = setup.inharmonicity();
        const double fMax = std::min (kMaxFreq, 0.45 * simRate);
        std::array<float, 512> coef {};
        int M = 0;
        for (; M < (int) coef.size() && M < N - 1; ++M)
        {
            const double m = M + 1;
            const double f = m * c / (2.0 * length) * std::sqrt (1.0 + B * m * m);
            if (f > fMax)
                break;
            coef[(size_t) M] = pluckModeCoefficient (M + 1, length, p, (float) f);
        }
        for (int i = 1; i < N; ++i)
        {
            const double th = kPi * i / N;
            const double c2 = 2.0 * std::cos (th);
            double sPrev = 0.0, sCur = std::sin (th), acc = 0.0;
            for (int m = 0; m < M; ++m)
            {
                acc += coef[(size_t) m] * sCur;
                const double sNext = c2 * sCur - sPrev;
                sPrev = sCur;
                sCur = sNext;
            }
            const float add = amp * (float) acc;
            u[i] += add; // displacement only: zero added velocity
        }
    }
    u[-1] = -u[1];
    u[N + 1] = -u[N - 1];
    v[-1] = -v[1];
    v[N + 1] = -v[N - 1];
    // The static bridge force steps; pre-charge the decimator so the FIR does not ring.
    decim.primeDelta (0, staticBridgeForce() - staticBefore);
    active = true;
    quietSamples = 0;
}

SSN_HOT_CLONES
void FdtdString::step (float tf) noexcept
{
    // Difference form: v = u^n − u^{n−1}. The small acceleration terms are added to v, so
    // single precision keeps the low partials in tune (the plain three-level form does not).
    float* __restrict up = u;
    const float* __restrict vp = v;
    float* __restrict vnp = vn;
    const float l2 = lam2 * (1.0f + tf);
    const float m2 = mu2, s1 = s1c, cc1 = c1, iv = inv0;
    const int n = N;

    // Main update; the tension share uses u^n (one sub-step behind: inaudible).
    float tm = 0.0f;
    SSN_SIMD_REDUCE (tm)
    for (int i = 1; i < n; ++i)
    {
        const float d2 = up[i + 1] - 2.0f * up[i] + up[i - 1];
        const float d4 = up[i + 2] - 4.0f * up[i + 1] + 6.0f * up[i] - 4.0f * up[i - 1] + up[i - 2];
        const float d2v = vp[i + 1] - 2.0f * vp[i] + vp[i - 1];
        vnp[i] = (cc1 * vp[i] + l2 * d2 - m2 * d4 + s1 * d2v) * iv;
        const float d = up[i] - up[i - 1];
        tm += d * d;
    }
    tensionTerm = tmScale * (tm + up[n - 1] * up[n - 1]);

    // External (palm) force, uniform per unit length.
    if (extForce != 0.0f)
    {
        const float fl = extForce / ((float) (extEnd - extStart + 1) * h);
        const float add = forceScale * fl * iv;
        for (int i = extStart; i <= extEnd; ++i)
            vnp[i] += add;
    }

    // Left-hand touch: centred point damping, (1+σ0k+σt k) Δ = (1+σ0k) Δfree − σt k v.
    if (touchEnd >= touchStart)
    {
        const float onePlusT = 1.0f / iv;
        const float inv = 1.0f / (onePlusT + touchBg);
        for (int i = touchStart; i <= touchEnd; ++i)
            vnp[i] = (onePlusT * vnp[i] - touchBg * vp[i]) * inv;
    }

    // Fingerboard: pointwise IEQ barrier, only where in contact or still carrying ψ.
    float contact = 0.0f;
    bool anyPsi = false;
    float* __restrict ps = psi.data() + G;
    const float* __restrict bar = barrier.data() + G;
    const float onePlus = 1.0f / iv;
    // Cheap SIMD test first: most of the time nothing touches the board.
    float maxEta = -1.0f;
    {
        const int a = contactStart, b = contactEnd;
        SSN_SIMD_REDUCE_MAX (maxEta)
        for (int i = a; i <= b; ++i)
            maxEta = std::max (maxEta, bar[i] - up[i]);
    }
    const int cEnd = (maxEta > 0.0f || psiActive) ? contactEnd : contactStart - 1;
    for (int i = contactStart; i <= cEnd; ++i)
    {
        const float eta = bar[i] - up[i];
        if (eta <= 0.0f && ps[i] == 0.0f)
            continue;
        const float g = eta > 0.0f ? gScale * std::pow (eta, gExp) : 0.0f;
        if (g == 0.0f)
        {
            ps[i] = 0.0f; // left contact: drop the stale auxiliary variable
            continue;
        }
        // (1+σ0k+β+γ) Δ = (1+σ0k) Δfree + k²/ρA (g ψ) − (β+γ) v,  Δ = u^{n+1} − u^n.
        // γ: centred contact damping −r u_t while touching (dissipative, so still stable).
        const float beta = forceScale * g * g * 0.25f;
        const float bg = beta + gammaContact;
        // Under the left-hand touch both act at once: undo the touch's own solve (recover
        // (1+σ0k) Δfree) and solve the two together, so the IEQ energy balance holds.
        const bool touched = i >= touchStart && i <= touchEnd;
        const float tbg = touched ? touchBg : 0.0f;
        const float numerFree = touched ? vnp[i] * (onePlus + tbg) + tbg * vp[i] : onePlus * vnp[i];
        const float dNew = (numerFree + forceScale * g * ps[i] - (bg + tbg) * vp[i]) / (onePlus + bg + tbg);
        const float du = dNew + vp[i]; // u^{n+1} − u^{n−1}
        const float f = g * ps[i] - 0.25f * g * g * du - (gammaContact / forceScale) * du;
        // ψ = √(2V) ≥ 0: a negative value would make the next touch attractive (sticky).
        ps[i] = std::max (ps[i] - 0.5f * g * du, 0.0f);
        vnp[i] = dNew;
        contact += f * h;
        anyPsi = true;
        maxPenetration = std::max (maxPenetration, bar[i] - (up[i] + dNew));
    }
    psiActive = anyPsi;

    vnp[0] = vnp[n] = 0.0f;
    vnp[-1] = -vnp[1];
    vnp[n + 1] = -vnp[n - 1];

    SSN_SIMD
    for (int i = -1; i <= n + 1; ++i)
        up[i] += vnp[i];

    decim.push ({ bridgeScale * up[1], contact, vnp[pickIdx] / k });

    float* t = v;
    v = vn;
    vn = t;
}

void FdtdString::tick (float tensionFactor) noexcept
{
    if (! active)
    {
        outBridge = outContact = outPickup = tensionTerm = 0.0f;
        return;
    }
    const float tf = std::clamp (tensionFactor, 0.0f, kMaxTensionFactor);
    for (int s = 0; s < os; ++s)
        step (tf);
    outBridge = decim.output (0);
    outContact = decim.output (1);
    outPickup = decim.output (2);

    // Sleep check every 32 samples: all points below 1 nm, nothing in contact.
    if (++sampleCounter >= 32)
    {
        sampleCounter = 0;
        float mx = 0.0f;
        const float* up = u;
        const int n = N;
        SSN_SIMD_REDUCE_MAX (mx)
        for (int i = 1; i < n; ++i)
            mx = std::max (mx, std::abs (up[i]));
        if (mx < 1.0e-9f && ! psiActive && extForce == 0.0f)
        {
            quietSamples += 32;
            if (quietSamples > (int) (0.05 * hostRate))
            {
                const int keepN = N;
                reset();
                N = keepN;
            }
        }
        else
            quietSamples = 0;
    }
}
} // namespace ssn

namespace ssn
{
bool FdtdString::isClearOfBoard (float fraction) const noexcept
{
    if (! active || psiActive || extForce != 0.0f)
        return false;
    const float* __restrict bar = barrier.data() + G;
    const float* __restrict up = u;
    float worst = -1.0f;
    const int a = contactStart, b = contactEnd;
    SSN_SIMD_REDUCE_MAX (worst)
    for (int i = a; i <= b; ++i)
        worst = std::max (worst, fraction * bar[i] - up[i]);
    return worst < 0.0f;
}

int FdtdString::projectToModes (float* qNow, float* qPrev, int maxModes) const noexcept
{
    const int M = std::min (maxModes, N - 1);
    for (int m = 0; m < M; ++m)
        qNow[m] = qPrev[m] = 0.0f;
    // q_m = (2/N) Σ u_i sin(m π i / N); sines by recurrence over m for each grid point.
    std::array<double, 512> accN {}, accP {};
    for (int i = 1; i < N; ++i)
    {
        const double th = kPi * i / N, c2 = 2.0 * std::cos (th);
        const double un = u[i], up = (double) u[i] - (double) v[i];
        double sPrev = 0.0, sCur = std::sin (th);
        for (int m = 0; m < M; ++m)
        {
            accN[(size_t) m] += un * sCur;
            accP[(size_t) m] += up * sCur;
            const double sNext = c2 * sCur - sPrev;
            sPrev = sCur;
            sCur = sNext;
        }
    }
    for (int m = 0; m < M; ++m)
    {
        qNow[m] = (float) (2.0 / N * accN[(size_t) m]);
        qPrev[m] = (float) (2.0 / N * accP[(size_t) m]);
    }
    return M;
}

void FdtdString::loadFromModes (const float* qNow, const float* qPrev, int numModes, const float* stepA,
                                const float* stepB) noexcept
{
    const int M = std::min (numModes, N - 1);
    for (int i = 1; i < N; ++i)
    {
        const double th = kPi * i / N, c2 = 2.0 * std::cos (th);
        double sPrev = 0.0, sCur = std::sin (th), an = 0.0, ap = 0.0;
        for (int m = 0; m < M; ++m)
        {
            an += qNow[m] * sCur;
            ap += qPrev[m] * sCur;
            const double sNext = c2 * sCur - sPrev;
            sPrev = sCur;
            sCur = sNext;
        }
        u[i] = (float) an;
        v[i] = (float) (an - ap);
    }
    u[0] = u[N] = v[0] = v[N] = 0.0f;
    u[-1] = -u[1];
    u[N + 1] = -u[N - 1];
    v[-1] = -v[1];
    v[N + 1] = -v[N - 1];
    psi.fill (0.0f);
    psiActive = false;
    decim.reset();
    if (stepA == nullptr || stepB == nullptr)
    {
        // The decimator history is stale: fill it with the current output.
        for (int t = 0; t < 64; ++t)
            decim.push ({ bridgeScale * u[1], 0.0f, v[pickIdx] / k });
    }
    else
    {
        // The past the decimator would have seen: each mode run backwards, the bridge
        // displacement and the pickup velocity summed over the mode shapes at their points.
        constexpr int T = decltype (decim)::kTaps;
        std::array<double, T + 1> bridge {}, pick {};
        const double s1 = kPi / N, sp = kPi * pickIdx / N;
        for (int m = 0; m < M; ++m)
        {
            const double a1 = std::sin ((m + 1) * s1), ap = std::sin ((m + 1) * sp);
            double qn = qNow[m], qp = qPrev[m]; // at steps 0 and −1
            bridge[0] += qn * a1;
            pick[0] += qn * ap;
            for (int j = 1; j <= T; ++j)
            {
                bridge[(size_t) j] += qp * a1;
                pick[(size_t) j] += qp * ap;
                const double older = stepA[m] * qp - stepB[m] * qn;
                qn = qp;
                qp = older;
            }
        }
        for (int j = T - 1; j >= 0; --j) // oldest first
            decim.push ({ bridgeScale * (float) bridge[(size_t) j], 0.0f,
                          (float) ((pick[(size_t) j] - pick[(size_t) j + 1]) / k) });
    }
    active = true;
    quietSamples = 0;
}
} // namespace ssn

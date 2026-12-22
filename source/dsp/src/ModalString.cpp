// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/ModalString.h"
#include "ssn/Simd.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kPickupX = 0.20f; // magnetic pickup position (m from the bridge)
    constexpr float kMaxModeFreq = 12000.0f;
}

void ModalString::prepare (double fs) noexcept
{
    sampleRate = fs;
    invK = (float) fs;
    reset();
    configure (setup, vertical);
}

void ModalString::reset() noexcept
{
    q.fill (0.0f);
    v.fill (0.0f);
    out = {};
    active = false;
    quietSamples = 0;
}

void ModalString::configure (const StringSetup& s, bool isVertical) noexcept
{
    setup = s;
    vertical = isVertical;
    length = s.length();
    tension = s.tension();

    const float c = s.waveSpeed();
    const float B = s.inharmonicity();
    const float fLim = (float) std::min ((double) kMaxModeFreq, 0.45 * sampleRate);
    const float df = c / (2.0f * length);
    const float detune = vertical ? std::pow (2.0f, s.material->polDetuneCents / 1200.0f) : 1.0f;

    int M = 0;
    while (M < kMaxModes)
    {
        const float m = (float) (M + 1);
        const float f = m * df * std::sqrt (1.0f + B * m * m) * detune;
        if (f > fLim)
            break;
        modeFreq[(size_t) M] = f;
        ++M;
    }
    // Modes that disappear (string got shorter) are silenced.
    for (int m = M; m < numModes; ++m)
        q[(size_t) m] = v[(size_t) m] = 0.0f;
    numModes = std::max (M, 1);

    const float k = 1.0f / (float) sampleRate;
    const float eaOver4T = s.axialStiffness() / (4.0f * tension);
    float xp = std::min (kPickupX, 0.5f * length); // as FdtdString: the hand-offs must agree
    for (int i = 0; i < numModes; ++i)
    {
        const float m = (float) (i + 1);
        const float kn = m * (float) kPi / length;
        const float wLin = 2.0f * (float) kPi * m * df;
        tmLin[(size_t) i] = (k * wLin) * (k * wLin);
        tmW[(size_t) i] = eaOver4T * kn * kn;
        bridgeW[(size_t) i] = tension * kn;
        pickW[(size_t) i] = std::sin (kn * xp);
        sigma[(size_t) i] = 6.9078f / s.material->t60 (modeFreq[(size_t) i], vertical)
                            + s.stopDamping (modeFreq[(size_t) i]);
        baseFreq[(size_t) i] = modeFreq[(size_t) i];
        baseTmLin[(size_t) i] = tmLin[(size_t) i];
        baseTmW[(size_t) i] = tmW[(size_t) i];
        baseBridgeW[(size_t) i] = bridgeW[(size_t) i];
        const double th = 2.0 * kPi * modeFreq[(size_t) i] / sampleRate;
        baseTheta[(size_t) i] = th;
        baseCos[(size_t) i] = std::cos (th);
        baseSin[(size_t) i] = std::sin (th);
    }
    updateTouch();
    updateCoefficients();
    updateBowWeights();
}

void ModalString::setTouch (float position, float width, float resistance) noexcept
{
    resistance = std::max (resistance, 0.0f);
    if (resistance == touchR && position == touchPos && width == touchWidth)
        return;
    const bool was = touchR > 0.0f;
    touchPos = position;
    touchWidth = std::max (width, 1.0e-4f);
    touchR = resistance;
    if (was || touchR > 0.0f)
    {
        updateTouch();
        updateCoefficients();
    }
}

void ModalString::updateTouch() noexcept
{
    if (touchR <= 0.0f)
    {
        std::fill (touchSigma.begin(), touchSigma.end(), 0.0f);
        return;
    }
    // Mean of sin²(κx) over the finger: ½ − ½ cos(2κx) sin(κw) / (κw).
    const float scale = touchR / (setup.linearDensity() * length);
    const float x = std::clamp (touchPos, 0.0f, length);
    for (int i = 0; i < numModes; ++i)
    {
        const float kn = (float) (i + 1) * (float) kPi / length;
        const float z = kn * touchWidth;
        const float sinc = z > 1.0e-6f ? std::sin (z) / z : 1.0f;
        touchSigma[(size_t) i] = scale * (0.5f - 0.5f * std::cos (2.0f * kn * x) * sinc);
    }
}

void ModalString::setBowContact (float position, float width) noexcept
{
    const bool widthChanged = std::abs (width - bowWidth) > 1.0e-4f;
    bowWidth = width;
    bowPos = position;
    if (widthChanged || std::abs (position - weightsPos) > 5.0e-4f)
        updateBowWeights();
}

void ModalString::setBow (float normalForce, float velocity, float noise) noexcept
{
    if (normalForce > 0.0f && bowForce <= 0.0f)
        friction.reset();
    bowForce = std::max (normalForce, 0.0f);
    if ((bowForce > 0.0f) != bowContact)
    {
        bowContact = bowForce > 0.0f;
        updateCoefficients();
    }
    bowVel = velocity;
    bowNoise = noise;
    if (bowForce > 0.0f)
    {
        active = true;
        quietSamples = 0;
    }
}

void ModalString::updateBowWeights() noexcept
{
    // A force F at the bow moves mode m by Δ(q[n+1] − q[n]) = k² (2 / (ρ L)) φ_m F.
    const float x = std::clamp (bowPos, 0.01f, 0.95f * length);
    weightsPos = bowPos;
    const float k = 1.0f / (float) sampleRate;
    const float g = k * k * 2.0f / (setup.linearDensity() * length);
    float sum = 0.0f;
    for (int i = 0; i < numModes; ++i)
    {
        const float m = (float) (i + 1);
        float w = std::sin (m * (float) kPi * x / length);
        // Hann-shaped contact of the hair ribbon (as the finger in pluckModeCoefficient).
        const float z = m * (float) kPi * bowWidth / (2.0f * length);
        if (z > 1.0e-6f)
        {
            const float d = 1.0f - (z / (float) kPi) * (z / (float) kPi);
            w *= std::abs (d) < 1.0e-4f ? 0.5f : std::sin (z) / (z * d);
        }
        bowW[(size_t) i] = w;
        bowG[(size_t) i] = g * w;
        sum += w * w;
    }
    for (int i = numModes; i < kMaxModes; ++i)
        bowW[(size_t) i] = bowG[(size_t) i] = 0.0f;
    admittance = invK * g * sum;
}

void ModalString::retune (float ratio) noexcept
{
    const double r = ratio;
    const float rf = ratio, rf2 = ratio * ratio;
    for (int i = 0; i < numModes; ++i)
    {
        const auto n = (size_t) i;
        // cos(θr) = cos θ cos δ − sin θ sin δ, δ = θ(r − 1) small: Taylor series to δ⁸ / δ⁹.
        const double d = baseTheta[n] * (r - 1.0), d2 = d * d;
        double cd, sd;
        if (d2 < 0.36)
        {
            cd = 1.0 - d2 / 2.0 * (1.0 - d2 / 12.0 * (1.0 - d2 / 30.0 * (1.0 - d2 / 56.0)));
            sd = d * (1.0 - d2 / 6.0 * (1.0 - d2 / 20.0 * (1.0 - d2 / 42.0 * (1.0 - d2 / 72.0))));
        }
        else
        {
            cd = std::cos (d);
            sd = std::sin (d);
        }
        const double c = baseCos[n] * cd - baseSin[n] * sd;
        const double e = decay[n];
        cb[n] = (float) (2.0 * e * c - 1.0 - e * e);
        modeFreq[n] = baseFreq[n] * rf;
        tmLin[n] = baseTmLin[n] * rf2;
        tmW[n] = baseTmW[n] * rf2;
        bridgeW[n] = baseBridgeW[n] * rf;
    }
}

void ModalString::setMuteDamping (float s) noexcept
{
    if (s == muteSigma)
        return;
    muteSigma = s;
    updateCoefficients();
}

void ModalString::updateCoefficients() noexcept
{
    const double k = 1.0 / sampleRate;
    for (int i = 0; i < numModes; ++i)
    {
        double sig = (double) sigma[(size_t) i] + muteSigma + touchSigma[(size_t) i];
        if (bowContact)
            sig += kBowLoss * std::pow (modeFreq[(size_t) i] / 1000.0, (double) kBowLossExponent);
        const double w = 2.0 * kPi * modeFreq[(size_t) i];
        const double e = std::exp (-sig * k);
        decay[(size_t) i] = e;
        const double a1 = 2.0 * e * std::cos (w * k), a2 = e * e;
        ca[(size_t) i] = (float) a2;
        cb[(size_t) i] = (float) (a1 - 1.0 - a2); // small: computed in double, exact in float
    }
}

float ModalString::getModeT60 (int m) const noexcept
{
    const float bow = bowContact ? kBowLoss * std::pow (modeFreq[(size_t) m] / 1000.0f, kBowLossExponent) : 0.0f;
    return 6.9078f / (sigma[(size_t) m] + muteSigma + touchSigma[(size_t) m] + bow);
}

void ModalString::pluck (const PluckParams& p, float gainScale) noexcept
{
    const float amp = p.amplitude * gainScale;
    for (int i = 0; i < numModes; ++i)
    {
        const float add = amp * pluckModeCoefficient (i + 1, length, p, modeFreq[(size_t) i]);
        q[(size_t) i] = q[(size_t) i] * p.retain + add;
        v[(size_t) i] *= p.retain; // zero added velocity
    }
    active = true;
    quietSamples = 0;
}

void ModalString::setState (const float* disp, const float* diff, int count) noexcept
{
    const int M = std::min (count, numModes);
    for (int i = 0; i < numModes; ++i)
    {
        q[(size_t) i] = i < M ? disp[i] : 0.0f;
        v[(size_t) i] = i < M ? diff[i] : 0.0f;
    }
    active = true;
    quietSamples = 0;
}

float ModalString::staticBridgeForce() const noexcept
{
    float f = 0.0f;
    for (int i = 0; i < numModes; ++i)
        f += bridgeW[(size_t) i] * q[(size_t) i];
    return f;
}

SSN_HOT_CLONES
void ModalString::tick (float tensionFactor) noexcept
{
    if (! active)
    {
        out = {};
        return;
    }
    if (bowForce > 0.0f)
    {
        tickBowed (tensionFactor);
        return;
    }

    float* __restrict qp = q.data();
    float* __restrict vp = v.data();
    const float* __restrict cap = ca.data();
    const float* __restrict cbp = cb.data();
    const float* __restrict tlp = tmLin.data();
    const float* __restrict twp = tmW.data();
    const float* __restrict bwp = bridgeW.data();
    const float* __restrict pwp = pickW.data();

    float bridge = 0.0f, pickup = 0.0f, tens = 0.0f;
    const int M = numModes;
    tensionFactor = std::clamp (tensionFactor, 0.0f, kMaxTensionFactor);
    SSN_SIMD_REDUCE (bridge, pickup, tens)
    for (int i = 0; i < M; ++i)
    {
        const float vn = cap[i] * vp[i] + (cbp[i] - tlp[i] * tensionFactor) * qp[i];
        const float qn = qp[i] + vn;
        pickup += pwp[i] * vn;
        vp[i] = vn;
        qp[i] = qn;
        bridge += bwp[i] * qn;
        tens += twp[i] * qn * qn;
    }
    out.bridge = bridge;
    out.pickup = pickup * invK;
    out.tension = tens;
    out.bowVelocity = 0.0f;

    // Go idle once the string is ~120 dB below a 1 N bridge force for 50 ms.
    if (std::abs (bridge) < 1.0e-6f)
    {
        if (++quietSamples > (int) (0.05 * sampleRate))
            reset();
    }
    else
        quietSamples = 0;
}
SSN_HOT_CLONES
void ModalString::tickBowed (float tensionFactor) noexcept
{
    float* __restrict qp = q.data();
    float* __restrict vp = v.data();
    const float* __restrict cap = ca.data();
    const float* __restrict cbp = cb.data();
    const float* __restrict tlp = tmLin.data();
    const float* __restrict twp = tmW.data();
    const float* __restrict bwp = bridgeW.data();
    const float* __restrict pwp = pickW.data();
    const float* __restrict wp = bowW.data();
    const float* __restrict gp = bowG.data();
    const int M = numModes;
    tensionFactor = std::clamp (tensionFactor, 0.0f, kMaxTensionFactor);

    // 1. Free step: where the string would go without the bow, and its velocity at the bow.
    float vFree = 0.0f;
    SSN_SIMD_REDUCE (vFree)
    for (int i = 0; i < M; ++i)
    {
        const float vn = cap[i] * vp[i] + (cbp[i] - tlp[i] * tensionFactor) * qp[i];
        vp[i] = vn;
        vFree += wp[i] * vn;
    }
    vFree *= invK;

    // 2. Friction, solved with the string's own response over this step.
    float fn = bowForce;
    if (bowNoise > 0.0f && ! friction.stuck)
    {
        noiseState = noiseState * 1664525u + 1013904223u;
        const float white = (float) (noiseState >> 8) * (1.0f / 8388608.0f) - 1.0f;
        fn *= 1.0f + bowNoise * white;
    }
    const auto r = friction.solve (vFree - bowVel, admittance, fn);
    const float force = r.force;
    out.bowVelocity = bowVel + r.slip;

    // 3. Apply the force and finish the step.
    float bridge = 0.0f, pickup = 0.0f, tens = 0.0f;
    SSN_SIMD_REDUCE (bridge, pickup, tens)
    for (int i = 0; i < M; ++i)
    {
        const float vn = vp[i] + gp[i] * force;
        const float qn = qp[i] + vn;
        pickup += pwp[i] * vn;
        vp[i] = vn;
        qp[i] = qn;
        bridge += bwp[i] * qn;
        tens += twp[i] * qn * qn;
    }
    out.bridge = bridge;
    out.pickup = pickup * invK;
    out.tension = tens;
    quietSamples = 0;
}
} // namespace ssn

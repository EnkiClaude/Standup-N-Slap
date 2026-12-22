// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BowedWaveguide.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
}

void BowedWaveguide::prepare (double fs, float lowestFrequencyHz)
{
    sampleRate = fs;
    const auto maxDelay = (size_t) std::ceil (fs / std::max (lowestFrequencyHz, 10.0f)) + 8;
    size_t size = 1;
    while (size < maxDelay)
        size <<= 1;
    bridgeLine.assign (size, 0.0f);
    nutLine.assign (size, 0.0f);
    mask = (uint32_t) (size - 1);
    reset();
    updateLoop (t60);
}

void BowedWaveguide::reset() noexcept
{
    std::fill (bridgeLine.begin(), bridgeLine.end(), 0.0f);
    std::fill (nutLine.begin(), nutLine.end(), 0.0f);
    writeIndex = 0;
    lpState = rState = apX1 = apY1 = envelope = nState = 0.0f;
    bowForce = bowVel = 0.0f;
    friction.reset();
    active = false;
    contact = damped = false;
    contactAmount = 0.0f;
    retuneIn = 0;
}

void BowedWaveguide::setNote (float f, float z, float t60s, float bright, float b) noexcept
{
    if (bridgeLine.empty())
        return;
    const float minHz = (float) (sampleRate / (double) (mask - 4));
    frequency = std::clamp (f, minHz, (float) (sampleRate * 0.2));
    impedance = std::max (z, 0.01f);
    brightness = std::clamp (bright, 0.0f, 1.0f);
    beta = std::clamp (b, 0.02f, 0.5f);
    t60 = std::max (t60s, 0.01f);
    damped = false;
    updateLoop (t60);
}

void BowedWaveguide::updateLoop (float t60s) noexcept
{
    const double w = 2.0 * kPi * frequency / sampleRate;
    // Bridge loss filter, as the plucked Eco string: H(z) = (1 − p) / (1 − p z⁻¹).
    lpPole = (float) (0.02 + (1.0 - brightness) * 0.55);
    const double p = lpPole;
    // Corner rounding while the bow touches: cascaded with the loss filter on the bridge side,
    // after the allpass on the nut side.
    const double fc = std::min ((double) kRoundingHarmonics * frequency, 0.4 * sampleRate);
    rPole = contactAmount * (float) std::exp (-2.0 * kPi * fc / sampleRate);
    const double r = rPole;
    auto phase = [w] (double pole) { return std::atan2 (pole * std::sin (w), 1.0 - pole * std::cos (w)) / w; };
    auto mag = [w] (double pole) { return (1.0 - pole) / std::sqrt (1.0 - 2.0 * pole * std::cos (w) + pole * pole); };
    const double lpPhaseDelay = phase (p) + phase (r);
    const double fn = std::min ((double) kNutRoundingHarmonics * frequency, 0.4 * sampleRate);
    nPole = contactAmount * (float) std::exp (-2.0 * kPi * fn / sampleRate);
    const double lpMag = mag (p) * mag (r) * mag (nPole);

    // One period = both round trips. The bridge side takes β of it, the nut side the rest
    // with the allpass covering the fraction (0.5 … 1.5 samples).
    const double total = sampleRate / (frequency * std::exp2 (contactAmount * kBowedSharpCents / 1200.0));
    bridgeDelay = std::clamp ((int) std::lround (beta * total - lpPhaseDelay), 1, (int) mask - 2);
    const double rest = total - bridgeDelay - lpPhaseDelay - phase (nPole);
    nutDelay = std::clamp ((int) std::floor (rest - 0.5), 1, (int) mask - 2);
    const double d = rest - nutDelay;
    apCoef = (float) std::clamp ((1.0 - d) / (1.0 + d), -0.999, 0.999);

    const double perPeriod = std::pow (10.0, -3.0 / (std::max ((double) t60s, 0.005) * frequency));
    lossGain = (float) std::min (perPeriod / lpMag, 0.99999);
}

void BowedWaveguide::setBow (float normalForce, float velocity, float noise) noexcept
{
    if (normalForce > 0.0f && bowForce <= 0.0f)
        friction.reset();
    bowForce = std::max (normalForce, 0.0f);
    if ((bowForce > 0.0f) != contact)
    {
        contact = bowForce > 0.0f;
        if (! active)
        {
            contactAmount = contact ? 1.0f : 0.0f; // a silent string: no need to fade
            updateLoop (damped ? releaseT60 : t60);
        }
        contactStep = (contact ? 1.0f : -1.0f) / (kContactRamp * (float) sampleRate);
        retuneIn = 0;
    }
    bowVel = velocity;
    bowNoise = noise;
    if (bowForce > 0.0f)
        active = true;
}

void BowedWaveguide::release (float t60s) noexcept
{
    damped = true;
    releaseT60 = t60s;
    updateLoop (t60s);
}

float BowedWaveguide::processSample() noexcept
{
    if (! active)
        return 0.0f;
    if (contactAmount != (contact ? 1.0f : 0.0f) && --retuneIn <= 0)
    {
        // Fade the bow's touch: the loop is retuned every 16 samples on the way.
        contactAmount = std::clamp (contactAmount + 16.0f * contactStep, 0.0f, 1.0f);
        updateLoop (damped ? releaseT60 : t60);
        retuneIn = 16;
    }

    // Waves arriving back at the bow: from the bridge through the loss filter, from the nut
    // through the allpass; both reflections invert.
    const float fromBridge = read (bridgeLine, writeIndex, bridgeDelay);
    lpState = (1.0f - lpPole) * fromBridge + lpPole * lpState;
    rState = (1.0f - rPole) * lpState + rPole * rState;
    const float inBridge = -lossGain * rState;
    const float fromNut = read (nutLine, writeIndex, nutDelay);
    const float ap = apCoef * fromNut + apX1 - apCoef * apY1;
    apX1 = fromNut;
    apY1 = ap;
    nState = (1.0f - nPole) * ap + nPole * nState;
    const float inNut = -nState;

    float force = 0.0f;
    if (bowForce > 0.0f)
    {
        float fn = bowForce;
        if (bowNoise > 0.0f && ! friction.stuck)
        {
            noiseState = noiseState * 1664525u + 1013904223u;
            fn *= 1.0f + bowNoise * ((float) (noiseState >> 8) * (2.0f / 16777216.0f) - 1.0f);
        }
        const float admittance = 0.5f / impedance;
        force = friction.solve (inBridge + inNut - bowVel, admittance, fn).force;
    }
    const float add = force * 0.5f / impedance;
    // Outgoing: each incoming wave passes through the bow point, plus the bow's push.
    bridgeLine[writeIndex] = inNut + add;
    nutLine[writeIndex] = inBridge + add;
    writeIndex = (writeIndex + 1) & mask;

    // The wave reaching the bridge and reflecting there pushes on it with 2 Z v.
    const float out = 2.0f * impedance * fromBridge;
    envelope = std::max (std::abs (fromBridge) + std::abs (fromNut), envelope * 0.9995f);
    if (bowForce <= 0.0f && envelope < 1.0e-6f)
    {
        reset();
        return 0.0f;
    }
    return out;
}
} // namespace ssn

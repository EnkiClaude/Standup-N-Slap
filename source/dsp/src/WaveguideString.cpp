// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/WaveguideString.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
}

void WaveguideString::prepare (double fs, float lowestFrequencyHz)
{
    sampleRate = fs;
    const auto maxDelay = (size_t) std::ceil (fs / std::max (lowestFrequencyHz, 10.0f)) + 8;

    size_t size = 1;
    while (size < maxDelay)
        size <<= 1;

    buffer.assign (size, 0.0f);
    scratch.assign (maxDelay, 0.0f);
    scratch2.assign (maxDelay, 0.0f);
    mask = (uint32_t) (size - 1);
    reset();
    updateLoop();
}

void WaveguideString::reset() noexcept
{
    std::fill (buffer.begin(), buffer.end(), 0.0f);
    writeIndex = 0;
    lpState = apX1 = apY1 = envelope = 0.0f;
    active = false;
    damped = false;
}

void WaveguideString::setParams (const StringParams& p) noexcept
{
    const auto old = params;
    params = p;
    params.pluckPosition = std::clamp (params.pluckPosition, 0.02f, 0.98f);
    params.brightness    = std::clamp (params.brightness, 0.0f, 1.0f);
    params.t60Seconds    = std::max (params.t60Seconds, 0.01f);
    params.releaseT60    = std::max (params.releaseT60, 0.005f);
    // Only what shapes the loop retunes it; a ringing note keeps its delay line length.
    if (params.brightness != old.brightness || params.t60Seconds != old.t60Seconds || params.releaseT60 != old.releaseT60)
        updateLoop (active);
}

void WaveguideString::updateLoop (bool keepDelay) noexcept
{
    if (buffer.empty())
        return;

    const double w = 2.0 * kPi * frequency / sampleRate;

    // Loss filter H(z) = (1 - p) / (1 - p z^-1). Darker strings (gut) = larger pole.
    lpPole = (float) (0.02 + (1.0 - params.brightness) * 0.55);
    const double p = lpPole;
    const double lpPhaseDelay = std::atan2 (p * std::sin (w), 1.0 - p * std::cos (w)) / w;
    const double lpMag = (1.0 - p) / std::sqrt (1.0 - 2.0 * p * std::cos (w) + p * p);

    // Delay budget: integer line + first-order allpass covering the fractional part (0.5..1.5).
    const double total = sampleRate / frequency;
    const double remaining = total - lpPhaseDelay;
    // A ringing note keeps its integer delay while the allpass can cover the change (a jump
    // of the read tap would click); otherwise the fraction stays within 0.5 … 1.5.
    if (! keepDelay || remaining - delayInt < 0.1 || remaining - delayInt > 1.9)
        delayInt = std::clamp ((int) std::floor (remaining - 0.5), 1, (int) mask - 2);
    const double d = remaining - delayInt;

    // Exact phase delay of the allpass at w is solved by a short Newton iteration
    // starting from the low-frequency approximation c = (1 - d) / (1 + d).
    double c = (1.0 - d) / (1.0 + d);
    for (int i = 0; i < 4; ++i)
    {
        auto apDelay = [w] (double coef)
        {
            // H(e^jw) = (c + e^-jw) / (1 + c e^-jw); phase delay = -arg(H) / w
            const double num = std::atan2 (-std::sin (w), coef + std::cos (w));
            const double den = std::atan2 (-coef * std::sin (w), 1.0 + coef * std::cos (w));
            return -(num - den) / w;
        };
        const double err = apDelay (c) - d;
        const double h = 1e-6;
        const double slope = (apDelay (c + h) - apDelay (c - h)) / (2.0 * h);
        if (std::abs (slope) < 1e-12)
            break;
        c = std::clamp (c - err / slope, -0.999, 0.999);
    }
    apCoef = (float) c;
    loopDelay = delayInt + lpPhaseDelay + d;

    // Per-period gain so the fundamental decays by 60 dB in T60 seconds.
    const double t60 = damped ? params.releaseT60 : params.t60Seconds;
    const double perPeriod = std::pow (10.0, -3.0 / (t60 * frequency));
    lossGain = (float) std::min (perPeriod / lpMag, 0.99999);
}

void WaveguideString::pluck (float frequencyHz, float amplitude, float fingerWidthScale) noexcept
{
    if (buffer.empty())
        return;

    const float minHz = (float) (sampleRate / (double) (scratch.size() - 4));
    frequency = std::clamp (frequencyHz, minHz, (float) (sampleRate * 0.25));
    damped = false;
    updateLoop();

    const int n = delayInt;
    const auto len = (size_t) n;

    // Re-stopping the string damps whatever was still vibrating.
    for (auto& s : buffer)
        s *= 0.2f;

    // Triangle over one loop period, peak at β: harmonic amplitudes ∝ sin(nπβ)/n²,
    // i.e. the pluck-position comb filter.
    const float beta = params.pluckPosition;
    const float peakPos = beta * (float) n;
    for (size_t i = 0; i < len; ++i)
    {
        const float x = (float) i;
        scratch[i] = x < peakPos ? x / peakPos : ((float) n - x) / ((float) n - peakPos);
    }

    // Soft finger: two passes of a circular box filter of the contact width
    // (≈ triangular kernel), i.e. a spatial low-pass on the pluck shape.
    const int width = std::max (1, (int) (params.fingerWidth * fingerWidthScale * (float) n));
    if (width > 1)
    {
        const int lo = -width / 2, hi = lo + width - 1;
        for (int pass = 0; pass < 2; ++pass)
        {
            float acc = 0.0f;
            for (int k = lo; k <= hi; ++k)
                acc += scratch[(size_t) (((k % n) + n) % n)];
            for (int i = 0; i < n; ++i)
            {
                scratch2[(size_t) i] = acc / (float) width;
                acc += scratch[(size_t) (((i + hi + 1) % n + n) % n)]
                     - scratch[(size_t) (((i + lo) % n + n) % n)];
            }
            std::copy (scratch2.begin(), scratch2.begin() + n, scratch.begin());
        }
    }

    // Remove DC and normalise.
    float mean = 0.0f, peak = 1e-9f;
    for (size_t i = 0; i < len; ++i)
        mean += scratch[i];
    mean /= (float) n;
    for (size_t i = 0; i < len; ++i)
        peak = std::max (peak, std::abs (scratch[i] - mean));

    const float gain = std::clamp (amplitude, 0.0f, 1.0f) / peak;
    for (size_t i = 0; i < len; ++i)
        buffer[(writeIndex - (uint32_t) n + (uint32_t) i) & mask] += (scratch[i] - mean) * gain;

    envelope = std::max (envelope, amplitude);
    active = true;
}

void WaveguideString::release() noexcept
{
    if (! active || damped)
        return;
    damped = true;
    updateLoop (true); // only the loss changes: the ringing note keeps its delay line length
}

float WaveguideString::processSample() noexcept
{
    if (! active)
        return 0.0f;

    const float x = buffer[(writeIndex - (uint32_t) delayInt) & mask];

    lpState = (1.0f - lpPole) * x + lpPole * lpState;
    const float v = lossGain * lpState;
    const float y = apCoef * v + apX1 - apCoef * apY1;
    apX1 = v;
    apY1 = y;

    buffer[writeIndex] = y;
    writeIndex = (writeIndex + 1) & mask;

    // Peak-hold follower (~0.6 s to fall 120 dB; re-triggered every period).
    envelope = std::max (std::abs (x), envelope * 0.9995f);
    if (envelope < 1.0e-5f)
    {
        reset();
        return 0.0f;
    }
    return x;
}
} // namespace ssn

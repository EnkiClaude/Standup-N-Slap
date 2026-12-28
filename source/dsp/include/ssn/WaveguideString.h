// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cstdint>
#include <vector>

namespace ssn
{
/** Parameters for one string. Values are physical / perceptual, not normalised. */
struct StringParams
{
    float t60Seconds    = 3.0f;  ///< decay time of the fundamental (steel ≈ 3–8 s, gut ≈ 1–3 s)
    float brightness    = 0.6f;  ///< 0..1, controls frequency-dependent loss (gut dark, steel bright)
    float pluckPosition = 0.28f; ///< β: pluck point as a fraction of string length from the bridge
    float fingerWidth   = 0.04f; ///< finger contact width as a fraction of string length (soft pluck)
    float releaseT60    = 0.08f; ///< decay once the left hand lifts / damps the string
};

/** Single-polarisation digital waveguide string (extended Karplus–Strong).

    This is the Phase-0 "Eco" core and the low-CPU fallback described in
    docs/PLAN.md §3.1. Loop = integer delay + one-pole loss filter + first-order
    allpass fractional delay (Jaffe–Smith tuning). The two-polarisation, dispersive,
    collision-capable cores replace it as the default in Phases 2–3.

    Real-time safe: all memory is allocated in prepare().
*/
class WaveguideString
{
public:
    void prepare (double sampleRate, float lowestFrequencyHz);
    void reset() noexcept;

    void setParams (const StringParams& p) noexcept;

    /** Stops the string at a new pitch and plucks it. amplitude is 0..1
        (a slap goes above, up to 4). releaseTime (s) is
        how slowly the finger lets go: the same first-order low-pass as pluckModeCoefficient. */
    void pluck (float frequencyHz, float amplitude, float fingerWidthScale = 1.0f, float releaseTime = 0.0f) noexcept;

    /** Left hand releases / damps the string. */
    void release() noexcept;

    float processSample() noexcept;

    bool isActive() const noexcept { return active; }
    float getFrequency() const noexcept { return frequency; }

    /** Total loop delay in samples that the current filter settings realise at f0 (for tests). */
    double getLoopDelaySamples() const noexcept { return loopDelay; }

private:
    void updateLoop (bool keepDelay = false) noexcept;

    std::vector<float> buffer, scratch, scratch2;
    uint32_t mask = 0, writeIndex = 0;
    int delayInt = 2;
    double sampleRate = 48000.0, loopDelay = 0.0;

    StringParams params;
    float frequency = 55.0f;
    bool damped = false, active = false;

    float lossGain = 0.99f, lpPole = 0.3f, lpState = 0.0f;
    float apCoef = 0.0f, apX1 = 0.0f, apY1 = 0.0f;
    float envelope = 0.0f;
};
} // namespace ssn

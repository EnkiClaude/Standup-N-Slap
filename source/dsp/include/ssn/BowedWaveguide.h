// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BowFriction.h"

#include <cstdint>
#include <vector>

namespace ssn
{
/** Bowed string for the Eco engine (docs/design/arco.md §5): the classic digital-waveguide
    bowed string (McIntyre, Schumacher & Woodhouse 1983; Smith 1986) with the same friction
    solver as the Standard engine.

    Velocity waves travel round two loops that meet at the bow: bow → bridge → bow (with the
    bridge's loss filter) and bow → nut → bow (with the fine-tuning allpass), both reflecting
    with inversion. At the bow the string's velocity with no bow force is the sum of the two
    incoming waves; the force adds F/(2Z) to each outgoing wave (the string's admittance at a
    point is 1/(2Z)). Its output is the bridge force, 2Z × the wave arriving at the bridge.

    Real-time safe: memory is allocated in prepare(). */
class BowedWaveguide
{
public:
    void prepare (double sampleRate, float lowestFrequencyHz);
    void reset() noexcept;

    /** A new note: pitch, the string's wave impedance Z (kg/s), the fundamental's decay time
        and brightness (as StringParams), and the bow position as a fraction β of the sounding
        length. The waves already on the string are kept (a bow change, or a slur). */
    void setNote (float frequencyHz, float impedance, float t60Seconds, float brightness, float beta) noexcept;

    /** Bow normal force (N, 0 = off), signed bow velocity (m/s) and rosin noise; every sample. */
    void setBow (float normalForce, float velocity, float noise) noexcept;

    /** The left hand damps the string (decay time in s). */
    void release (float t60Seconds) noexcept;

    /** Advances one sample; returns the force on the bridge (N). */
    float processSample() noexcept;

    bool isActive() const noexcept { return active; }
    /** While the bow touches the string, a one-pole low-pass in each loop rounds the
        Helmholtz corner, standing in for the hair's width and torsion (the contact loss of
        ModalString): at kRoundingHarmonics × f0 on the bridge side, kNutRoundingHarmonics × f0
        on the nut side. Over 99 notes, pressures and velocities (docs/design/arco.md §5),
        97 settle into one slip per period (48 with the bridge side alone at 35 × f0, 16 with
        none), and the spectrum falls off much as the Standard engine's bowed string does. */
    static constexpr float kRoundingHarmonics = 10.0f;
    static constexpr float kNutRoundingHarmonics = 6.0f;
    /** The friction flattens the rounded loop by 3–15 cents (more at loud dynamics): while the
        bow touches, the loop is tuned this much sharp (mean error then +0.3 cents, worst 7.6
        over B0–G4 at velocities 0.3–1). */
    static constexpr float kBowedSharpCents = 9.0f;
    bool isStuck() const noexcept { return friction.stuck; }
    float getFrequency() const noexcept { return frequency; }

private:
    void updateLoop (float t60Seconds) noexcept;
    float read (const std::vector<float>& line, uint32_t w, int delay) const noexcept
    {
        return line[(w - (uint32_t) delay) & mask];
    }

    std::vector<float> bridgeLine, nutLine;
    uint32_t mask = 0, writeIndex = 0;
    double sampleRate = 48000.0;
    int bridgeDelay = 2, nutDelay = 2;
    bool contact = false, damped = false;
    /** The bow's touch fades in and out over kContactRamp instead of switching the rounding
        poles and the loop tuning at once, which clicked (ricochet, spiccato). */
    static constexpr float kContactRamp = 0.01f;
    float contactAmount = 0.0f, contactStep = 0.0f;
    int retuneIn = 0;
    float nPole = 0.0f, nState = 0.0f;
    float releaseT60 = 0.1f;
    float frequency = 55.0f, impedance = 3.0f, brightness = 0.6f, beta = 0.1f, t60 = 3.0f;
    float lossGain = 0.99f, lpPole = 0.3f, lpState = 0.0f, rPole = 0.0f, rState = 0.0f;
    float apCoef = 0.0f, apX1 = 0.0f, apY1 = 0.0f;
    float bowForce = 0.0f, bowVel = 0.0f, bowNoise = 0.0f, envelope = 0.0f;
    uint32_t noiseState = 0x2545F491u;
    BowFriction friction;
    bool active = false;
};
} // namespace ssn

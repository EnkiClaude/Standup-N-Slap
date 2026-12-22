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
    /** While the bow touches the string, a one-pole low-pass at this many harmonics of the
        note rounds the Helmholtz corner, standing in for the hair's width and torsion (the
        contact loss of ModalString). Measured over 99 notes, pressures and velocities
        (docs/design/arco.md §5): about half settle into one slip per period with it, one in
        six without; the Standard engine's frequency-law contact loss did worse here (it
        raises the minimum bow force). The others settle into two or three slips per period:
        in tune, but rougher. */
    static constexpr float kRoundingHarmonics = 35.0f;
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

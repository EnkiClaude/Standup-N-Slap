// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BowFriction.h"
#include "ssn/StringPhysics.h"

#include <array>
#include <cstdint>

namespace ssn
{
/** One polarisation of a string as a bank of damped modes (docs/design/string-core.md).

    Per mode: exact two-step recursion of a damped oscillator,
        q[n+1] = a1 q[n] − a2 q[n−1] − (k ω_lin)² (ΔT/T) q[n]
    evaluated in difference form (v = q[n] − q[n−1]; v ← a2 v + (a1 − 1 − a2 − …) q; q ← q + v)
    so that single precision keeps low partials in tune at high sample rates.
    with arbitrary T60(f) (material curve + stopping-finger loss + mute), exact stiff-string
    partials f_m = m f0 √(1 + B m²), and the Kirchhoff–Carrier tension term supplied from
    outside so both polarisations share it. Used for the horizontal polarisation in the
    hybrid string. No collisions (those live in FdtdString).

    Real-time safe: fixed-size storage, no allocation after construction.
*/
class ModalString
{
public:
    static constexpr int kMaxModes = 320;

    void prepare (double sampleRate) noexcept;
    void reset() noexcept;

    /** Recomputes modes for a new stopping point / material. Mode amplitudes are kept,
        so calling this every block during a glide slides the pitch smoothly. */
    void configure (const StringSetup& setup, bool vertical = false) noexcept;

    /** Cheap pitch change for expression (vibrato, small bends): every mode frequency of the
        last configure() is scaled by ratio (≈ ±3 %), without re-deriving losses or
        inharmonicity. No transcendental functions per mode. */
    void retune (float ratio) noexcept;

    /** Adds damping on all modes (1/s); 0 = none. Used for left-hand release and mutes. */
    void setMuteDamping (float sigma) noexcept;

    /** A light left-hand touch (natural / artificial harmonics): a point damper of
        resistance R (kg/s) spread over `width` around positionFromBridge (m). Mode m gains
        σ_m = R · mean(sin²(mπx/L)) / (ρL) over the touch, so modes with a node under the
        finger survive and the rest die away. R = 0 lifts the finger. */
    void setTouch (float positionFromBridge, float width, float resistance) noexcept;
    bool isTouched() const noexcept { return touchR > 0.0f; }
    float touchPosition() const noexcept { return touchPos; } ///< from the bridge (m)

    /** Scales existing vibration by p.retain and adds a pluck of p.amplitude × gainScale. */
    void pluck (const PluckParams& p, float gainScale) noexcept;

    /** Where the bow touches: distance from the bridge (m) and hair-ribbon width (m). The
        width smooths the contact like a finger does a pluck. Mode weights are recomputed
        only when the contact moves by more than 0.5 mm (and at every configure). */
    void setBowContact (float positionFromBridge, float width) noexcept;
    /** Bow normal force (N; 0 = bow off the string), bow velocity (m/s, signed: down / up
        bow) and rosin noise (relative fluctuation of the friction while sliding, 0..~0.3).
        Can change every sample. */
    void setBow (float normalForce, float velocity, float noise) noexcept;
    bool isBowed() const noexcept { return bowForce > 0.0f; }
    /** Loss added while the hair touches the string (its compliance and the torsional motion
        it excites), σ = kBowLoss · (f / 1 kHz)^kBowLossExponent (1/s) [est: 35 is the least
        that lets steel settle into Helmholtz motion; 50 makes the steel open E settle at
        every velocity (docs/design/arco.md §2.3)]. Switched with the bow's contact. */
    static constexpr float kBowLoss = 50.0f;
    static constexpr float kBowLossExponent = 1.8f;
    /** String velocity at the bow (m/s) and whether the hair held the string, last sample. */
    float bowPointVelocity() const noexcept { return out.bowVelocity; }
    bool bowStuck() const noexcept { return friction.stuck; }
    /** One-step admittance of the string at the bow point (m/s per N). */
    float bowAdmittance() const noexcept { return admittance; }

    /** Advances one sample. tensionFactor = ΔT/T (shared between polarisations). */
    void tick (float tensionFactor) noexcept;

    float bridgeForce() const noexcept { return out.bridge; }
    float pickupVelocity() const noexcept { return out.pickup; }
    /** Σ EA/(4T) (mπ/L)² q_m² of this polarisation (its share of ΔT/T). */
    float tensionShare() const noexcept { return out.tension; }

    /** Bridge force implied by the current displacement (for filter priming). */
    float staticBridgeForce() const noexcept;

    bool isActive() const noexcept { return active; }

    /** Raw state access for hand-offs: displacement q[n] and difference q[n] − q[n−1]. */
    float getDisplacement (int m) const noexcept { return q[(size_t) m]; }
    float getDifference (int m) const noexcept { return v[(size_t) m]; }
    void setState (const float* displacement, const float* difference, int count) noexcept;
    int getNumModes() const noexcept { return numModes; }
    float getModeFrequency (int m) const noexcept { return modeFreq[(size_t) m]; }
    float getModeT60 (int m) const noexcept;

private:
    void updateCoefficients() noexcept;
    void updateBowWeights() noexcept;
    void updateTouch() noexcept;
    void tickBowed (float tensionFactor) noexcept;

    alignas (32) std::array<float, kMaxModes> q {}, v {}, ca {}, cb {}, tmLin {}, tmW {},
                                               bridgeW {}, pickW {}, modeFreq {}, sigma {};
    // State of the last configure(), the reference for retune()
    alignas (32) std::array<float, kMaxModes> baseFreq {}, baseTmLin {}, baseTmW {}, baseBridgeW {};
    alignas (32) std::array<double, kMaxModes> baseCos {}, baseSin {}, baseTheta {}, decay {};
    int numModes = 0;
    double sampleRate = 48000.0;
    float muteSigma = 0.0f;
    float length = 1.0f, tension = 300.0f, invK = 48000.0f;
    StringSetup setup;
    bool vertical = false, active = false;
    int quietSamples = 0;

    // Bow
    alignas (32) std::array<float, kMaxModes> bowW {}, bowG {};
    BowFriction friction;
    float bowPos = 0.12f, bowWidth = 0.015f, bowForce = 0.0f, bowVel = 0.0f, bowNoise = 0.0f;
    float admittance = 0.0f, weightsPos = -1.0f;
    bool bowContact = false;
    uint32_t noiseState = 0x1234567u;

    // Left-hand touch (harmonics)
    alignas (32) std::array<float, kMaxModes> touchSigma {};
    float touchPos = 0.5f, touchWidth = 0.01f, touchR = 0.0f;

    struct Outputs { float bridge = 0.0f, pickup = 0.0f, tension = 0.0f, bowVelocity = 0.0f; } out;
};
} // namespace ssn

// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Decimator.h"
#include "ssn/StringPhysics.h"

#include <array>

namespace ssn
{
/** Vertical polarisation of a string as a finite-difference stiff string with a
    distributed fingerboard barrier (docs/design/string-core.md):

      ρA u_tt = T(1+ΔT/T) u_xx − EI u_xxxx − 2ρAσ0 u_t + 2ρAσ1 u_txx + f_contact

    The contact force uses the IEQ (energy-quadratised) update, which is pointwise in this
    scheme — no linear solve — and stable for any contact stiffness. Runs 2× oversampled at
    host rates ≤ 48 kHz. Sleeps when silent. Real-time safe after prepare().
*/
class FdtdString
{
public:
    static constexpr int kMaxPoints = 640;
    /** retune() can raise the pitch of a fresh grid by this many semitones and stay stable. */
    static constexpr float kRetuneSemitones = 0.5f;

    void prepare (double hostSampleRate) noexcept;
    void reset() noexcept;

    /** New stopping point / material. glide = true keeps the grid while that is stable
        (smooth pitch slides); otherwise the state is re-sampled onto a new grid. */
    void configure (const StringSetup& setup, bool glide = false) noexcept;

    /** Cheap pitch change for expression: the grid of the last configure() is kept and
        shortened by ratio (λ² ∝ r², μ² ∝ r⁴; κ does not depend on length). The barrier and
        loss fit are not recomputed. Returns false when the grid would become unstable:
        then call configure(). */
    bool retune (float ratio) noexcept;

    void setMuteDamping (float sigma) noexcept;
    void pluck (const PluckParams& p, float gainScale) noexcept;

    /** External force (N, + = away from the board) spread over [position ± width/2] (m from
        the bridge). Used for the palm of a hand slap. Held until changed. */
    void setExternalForce (float position, float width, float newtons) noexcept;

    /** Light left-hand touch (harmonics): a point damper of resistance R (kg/s) spread over
        [position ± width/2] (m from the bridge), centred in time (unconditionally stable).
        R = 0 lifts the finger. */
    void setTouch (float position, float width, float resistance) noexcept;

    /** Bridge force implied by the current displacement (for filter priming). */
    float staticBridgeForce() const noexcept;

    /** Advances one HOST sample (runs the oversampled sub-steps). */
    void tick (float tensionFactor) noexcept;

    float bridgeForce() const noexcept { return outBridge; }
    float contactForce() const noexcept { return outContact; }
    float pickupVelocity() const noexcept { return outPickup; }
    /** EA/(2TL) ∫ u_x² dx of this polarisation (its share of ΔT/T). */
    float tensionShare() const noexcept { return tensionTerm; }

    bool isActive() const noexcept { return active; }

    /** True when the string is above `fraction` × gap everywhere over the board, nothing is in
        contact and no external force acts: it cannot reach the board soon. */
    bool isClearOfBoard (float fraction) const noexcept;

    /** Sine-transform coefficients of u^n and u^{n−1} (one simulation step earlier) for
        modes 1..M; returns the number of modes written (≤ N − 1). */
    int projectToModes (float* qNow, float* qPrev, int maxModes) const noexcept;

    /** Sets the state from modal coefficients (as projectToModes) and wakes the string.
        With stepA / stepB (per mode), the decimator's history is filled with the modes' past,
        q(t − k) = stepA q(t) − stepB q(t + k), so the output carries on without a jump;
        without them it holds the current output. */
    void loadFromModes (const float* qNow, const float* qPrev, int numModes, const float* stepA = nullptr,
                        const float* stepB = nullptr) noexcept;

    double getSimulationRate() const noexcept { return simRate; }
    /** Group delay of the outputs in simulation steps (the decimation filter). */
    int getOutputDelay() const noexcept { return decim.getDelay(); }
    int getNumPoints() const noexcept { return N; }
    int getOversampling() const noexcept { return os; }
    float getMaxPenetration() const noexcept { return maxPenetration; }
    void clearMaxPenetration() noexcept { maxPenetration = 0.0f; }

private:
    static constexpr int G = 2; // ghost points each side
    void step (float tensionFactor) noexcept;
    void computeLoss() noexcept;
    void computeCoefficients() noexcept;
    void computeBarrier() noexcept;
    void regrid (int oldN) noexcept;
    void updateExternalRange() noexcept;
    void updateTouchRange() noexcept;

    alignas (32) std::array<float, kMaxPoints + 2 * G + 1> bufA {}, bufB {}, bufC {}, barrier {}, psi {}, tmp {};
    float* u = nullptr;  // displacement at time n
    float* v = nullptr;  // u^n − u^{n−1}
    float* vn = nullptr; // u^{n+1} − u^n (scratch)

    StringSetup setup;
    double hostRate = 48000.0, simRate = 96000.0;
    int os = 2, N = 0, contactStart = 0, contactEnd = 0, pickIdx = 1;
    float k = 0.0f, h = 0.0f, length = 1.0f, tension = 300.0f, rhoA = 0.03f;
    float lam2 = 0.0f, mu2 = 0.0f, sigma0 = 0.0f, sigma1 = 0.0f, muteSigma = 0.0f;
    float baseH = 0.0f, baseLength = 1.0f, baseLam2 = 0.0f, baseMu2 = 0.0f, hStable = 0.0f; // retune() reference
    float tensionTerm = 0.0f, alpha = 1.5f, kContact = 0.0f, gammaContact = 0.0f, gScale = 0.0f, gExp = 0.25f;
    float c1 = 1.0f, inv0 = 1.0f, s1c = 0.0f, forceScale = 0.0f, tmScale = 0.0f, bridgeScale = 0.0f;
    float extForce = 0.0f; int extStart = 0, extEnd = -1; float extPos = 0.0f, extWidth = 0.0f;
    float touchR = 0.0f, touchPos = 0.5f, touchWidth = 0.01f, touchBg = 0.0f; int touchStart = 0, touchEnd = -1;
    float outBridge = 0.0f, outContact = 0.0f, outPickup = 0.0f, maxPenetration = 0.0f;
    bool active = false, psiActive = false;
    int quietSamples = 0, sampleCounter = 0;
    Decimator<3> decim;
};
} // namespace ssn

// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/HybridString.h"

#include <array>
#include <cmath>

namespace ssn
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;
    constexpr float kClearFraction = 0.4f; ///< hand off when the string stays above 40 % of the gap
    constexpr double kClearTime = 0.1;     ///< … for this long
    constexpr double kMinGridTime = 0.15;  ///< never hand off sooner than this after an excitation
    // A muted string (hand slap, release, ghost: T60 < 0.23 s) is dying away, so a hand-off
    // transient cannot be heard: it goes back to the cheap modal form much sooner (Phase 6).
    constexpr float kFastLodSigma = 30.0f;
    constexpr double kMutedClearTime = 0.02, kMutedMinGridTime = 0.04;

    /** Damped mode q(t) = e^{−σt}(C cos ωt + S sin ωt) through q(0) = q0 and q(−k) = qk,
        evaluated at t = tau. Moves a mode's state through time exactly. */
    double modeAt (double q0, double qk, double k, double w, double sigma, double tau) noexcept
    {
        const double sk = std::sin (w * k);
        if (std::abs (sk) < 1e-6)
            return q0;
        const double C = q0;
        const double S = (C * std::cos (w * k) - qk * std::exp (-sigma * k)) / sk;
        return std::exp (-sigma * tau) * (C * std::cos (w * tau) + S * std::sin (w * tau));
    }
}

void HybridString::prepare (double sampleRate) noexcept
{
    fs = sampleRate;
    horiz.prepare (sampleRate);
    vertModal.prepare (sampleRate);
    vert.prepare (sampleRate);
    fadeLength = (int) (0.01 * sampleRate);
    applySetup (false);
    reset();
}

void HybridString::reset() noexcept
{
    // A slide in progress ends at its note, and every model (an idle grid included) is set
    // to the sounding pitch.
    setup.semitones = targetSemis;
    glideStep = 0.0f;
    applySetup (false);
    horiz.reset();
    vertModal.reset();
    vert.reset();
    drive = contact = pickup = 0.0f;
    onGrid = true;
    fadePos = -1;
    clearSamples = sinceExcite = lodCounter = 0;
}

void HybridString::applySetup (bool glide) noexcept
{
    appliedOffset = baseOffset = pitchOffset;
    vertStale = false;
    auto s = setup;
    s.semitones += appliedOffset;
    horiz.configure (s, false);
    vertModal.configure (s, true);
    vert.configure (s, glide);
}

void HybridString::applyOffset() noexcept
{
    const float d = pitchOffset - baseOffset;
    if (std::abs (d) > kRetuneRange)
    {
        applySetup (true);
        return;
    }
    const float r = std::exp2 (d / 12.0f);
    if (onGrid) // the grid is running (also while it fades out to the modal copy)
    {
        if (! vert.retune (r))
        {
            // A grid kept through a glide has no headroom: build a fresh one (once).
            applySetup (false);
            return;
        }
    }
    else
        vertStale = true; // the grid is idle: re-tuned when the string goes back onto it
    horiz.retune (r);
    vertModal.retune (r);
    appliedOffset = pitchOffset;
}

void HybridString::setStop (const StringSetup& s, float glideSeconds) noexcept
{
    const float from = setup.semitones;
    targetSemis = s.semitones;
    setup = s;
    if (glideSeconds > 0.0f && from != targetSemis && isActive())
    {
        setup.semitones = from;
        const float steps = std::fmax (1.0f, glideSeconds * (float) fs / kGlideInterval);
        glideStep = (targetSemis - from) / steps;
        glideCounter = 0;
        applySetup (true);
    }
    else
    {
        glideStep = 0.0f;
        applySetup (false);
    }
}

float HybridString::staticBridgeDrive() const noexcept
{
    const float v = onGrid ? vert.staticBridgeForce() : vertModal.staticBridgeForce();
    return v + kHorizontalCoupling * horiz.staticBridgeForce();
}

void HybridString::moveToGrid() noexcept
{
    sinceExcite = 0;
    clearSamples = 0;
    if (fadePos >= 0) // the grid is still running: just drop the modal copy
    {
        fadePos = -1;
        vertModal.reset();
        onGrid = true;
        return;
    }
    if (onGrid)
        return;
    onGrid = true;
    if (vertStale)
    {
        // Expression moved the pitch while the grid was idle: bring it to the sounding pitch,
        // from the same base as the modal models so later retunes stay relative to it.
        auto s = setup;
        s.semitones += baseOffset;
        vert.configure (s, false);
        if (appliedOffset != baseOffset && ! vert.retune (std::exp2 ((appliedOffset - baseOffset) / 12.0f)))
            applySetup (false);
        vertStale = false;
    }
    if (! vertModal.isActive())
        return;

    // Modal state (what is heard now) → grid state D later (the grid output lags by the
    // decimator's group delay D) and one simulation step before that.
    const int M = vertModal.getNumModes();
    std::array<float, ModalString::kMaxModes> qn {}, qp {}, stepA {}, stepB {};
    const double kh = 1.0 / fs, ks = 1.0 / vert.getSimulationRate(), D = vert.getOutputDelay() * ks;
    for (int m = 0; m < M; ++m)
    {
        const double q0 = vertModal.getDisplacement (m);
        const double qh = q0 - vertModal.getDifference (m);
        const double w = 2.0 * kPi * vertModal.getModeFrequency (m), sg = 6.9078 / vertModal.getModeT60 (m);
        qn[(size_t) m] = (float) modeAt (q0, qh, kh, w, sg, D);
        qp[(size_t) m] = (float) modeAt (q0, qh, kh, w, sg, D - ks);
        // A damped mode one step back: q(t − k) = 2 cos(wk) e^{σk} q(t) − e^{2σk} q(t + k).
        stepA[(size_t) m] = (float) (2.0 * std::cos (w * ks) * std::exp (sg * ks));
        stepB[(size_t) m] = (float) std::exp (2.0 * sg * ks);
    }
    // The decimator's history gets the modes' real past, so the output carries on smoothly.
    vert.loadFromModes (qn.data(), qp.data(), M, stepA.data(), stepB.data());
    vertModal.reset();
}

void HybridString::moveToModes() noexcept
{
    std::array<float, ModalString::kMaxModes> qn {}, qp {};
    const int M = vert.projectToModes (qn.data(), qp.data(), vertModal.getNumModes());
    // Grid state → modal state at the time the grid output currently represents (D earlier).
    const double kh = 1.0 / fs, ks = 1.0 / vert.getSimulationRate(), D = vert.getOutputDelay() * ks;
    for (int m = 0; m < M; ++m)
    {
        const double q0 = qn[(size_t) m], q1 = qp[(size_t) m];
        const double w = 2.0 * kPi * vertModal.getModeFrequency (m), sg = 6.9078 / vertModal.getModeT60 (m);
        const double a = modeAt (q0, q1, ks, w, sg, -D);
        const double b = modeAt (q0, q1, ks, w, sg, -D - kh);
        qn[(size_t) m] = (float) a;
        qp[(size_t) m] = (float) (a - b); // → difference
    }
    vertModal.setState (qn.data(), qp.data(), M);
    fadePos = 0;
}

void HybridString::pluck (const PluckParams& p, float gain) noexcept
{
    moveToGrid();
    const float vf = std::fmin (std::fmax (p.verticalFraction, 0.0f), 1.0f);
    horiz.pluck (p, gain * std::sqrt (1.0f - vf * vf));
    vert.pluck (p, gain);
}

void HybridString::setExternalForce (float position, float width, float newtons) noexcept
{
    if (newtons != 0.0f)
        moveToGrid();
    vert.setExternalForce (position, width, newtons);
}

void HybridString::setMute (float sigma) noexcept
{
    muteSigma = sigma;
    horiz.setMuteDamping (sigma);
    vertModal.setMuteDamping (sigma);
    vert.setMuteDamping (sigma);
}

void HybridString::tick() noexcept
{
    const bool offsetMoved = std::abs (pitchOffset - appliedOffset) > 1.0e-4f;
    if ((glideStep != 0.0f || offsetMoved) && ++glideCounter >= kGlideInterval)
    {
        glideCounter = 0;
        if (glideStep != 0.0f)
        {
            float s = setup.semitones + glideStep;
            if ((glideStep > 0.0f && s >= targetSemis) || (glideStep < 0.0f && s <= targetSemis))
            {
                s = targetSemis;
                glideStep = 0.0f;
            }
            setup.semitones = s;
            applySetup (true);
        }
        else
            applyOffset(); // expression only: cheap retune
    }

    float v = 0.0f, pv = 0.0f;
    if (onGrid)
    {
        const float tf = horiz.tensionShare() + vert.tensionShare();
        horiz.tick (tf);
        vert.tick (tf);
        v = vert.bridgeForce();
        pv = vert.pickupVelocity();
        contact = vert.contactForce();

        if (fadePos >= 0)
        {
            vertModal.tick (tf);
            const float a = (float) fadePos / (float) fadeLength;
            v += a * (vertModal.bridgeForce() - v);
            pv += a * (vertModal.pickupVelocity() - pv);
            if (++fadePos >= fadeLength)
            {
                fadePos = -1;
                onGrid = false;
                vert.reset();
            }
        }
        else if (lodEnabled && ++lodCounter >= kLodInterval)
        {
            lodCounter = 0;
            sinceExcite += kLodInterval;
            if (vert.isActive() && glideStep == 0.0f && vert.isClearOfBoard (kClearFraction))
                clearSamples += kLodInterval;
            else
                clearSamples = 0;
            const bool muted = muteSigma >= kFastLodSigma;
            const double clearTime = muted ? kMutedClearTime : kClearTime;
            const double minGrid = muted ? kMutedMinGridTime : kMinGridTime;
            if (clearSamples >= (int) (clearTime * fs) && sinceExcite >= (int) (minGrid * fs))
                moveToModes();
        }
    }
    else
    {
        const float tf = horiz.tensionShare() + vertModal.tensionShare();
        horiz.tick (tf);
        vertModal.tick (tf);
        v = vertModal.bridgeForce();
        pv = vertModal.pickupVelocity();
        contact = 0.0f;
    }
    drive = v + kHorizontalCoupling * horiz.bridgeForce();
    pickup = pv + kPickupHorizontal * horiz.pickupVelocity();
}
} // namespace ssn

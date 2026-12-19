// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <cmath>

namespace ssn
{
/** Bow–string friction (docs/design/arco.md).

    Rosin friction as a function of the sliding speed only, the hyperbolic curve fitted to
    rosin by Smith & Woodhouse (2000):
        μ(Δv) = μd + (μs − μd) · v0 / (v0 + |Δv|)
    The force is solved implicitly with the string at the bow: over one time step the string's
    velocity there is v = vFree + Y·F, where vFree is the velocity it would have with no bow
    and Y the string's one-step admittance at the bow (m/s per N). Sticking holds while the
    force it needs stays within μs·Fn; sliding solves the curve exactly (a quadratic). Where
    the two overlap (the curve is falling), the previous state is kept (Friedlander's
    construction), which gives the hysteresis of real stick–slip.

    Real-time safe; no state other than the stick/slip flag. */
struct BowFriction
{
    static constexpr float kMuStatic = 0.8f;
    static constexpr float kMuDynamic = 0.3f;
    static constexpr float kV0 = 0.1f; ///< m/s

    static float mu (float slip) noexcept
    {
        return kMuDynamic + (kMuStatic - kMuDynamic) * kV0 / (kV0 + std::abs (slip));
    }

    struct Result
    {
        float force = 0.0f; ///< on the string, N (opposes the slip)
        float slip = 0.0f;  ///< string velocity − bow velocity after the step, m/s
        bool stuck = true;
    };

    bool stuck = true;
    float lastSign = 1.0f;

    void reset() noexcept
    {
        stuck = true;
        lastSign = 1.0f;
    }

    /** freeSlip = vFree − bow velocity; admittance Y > 0; normal force Fn ≥ 0. */
    Result solve (float freeSlip, float admittance, float normalForce) noexcept
    {
        Result r;
        if (normalForce <= 0.0f || admittance <= 0.0f)
        {
            stuck = false;
            r.slip = freeSlip;
            r.stuck = false;
            return r;
        }
        const float stickForce = -freeSlip / admittance;
        const bool canStick = std::abs (stickForce) <= kMuStatic * normalForce;

        float slip = 0.0f;
        bool slipping = false;
        if (stuck)
        {
            if (! canStick)
                slipping = slipSolution (freeSlip, admittance, normalForce, freeSlip >= 0.0f ? 1.0f : -1.0f, slip);
        }
        else
        {
            // Keep sliding in the same direction while that is still a solution.
            slipping = slipSolution (freeSlip, admittance, normalForce, lastSign, slip);
            if (! slipping && ! canStick)
                slipping = slipSolution (freeSlip, admittance, normalForce, freeSlip >= 0.0f ? 1.0f : -1.0f, slip);
        }

        if (! slipping)
        {
            stuck = true;
            r.force = stickForce;
            r.slip = 0.0f;
            r.stuck = true;
            return r;
        }
        stuck = false;
        lastSign = slip >= 0.0f ? 1.0f : -1.0f;
        r.slip = slip;
        r.force = -lastSign * normalForce * mu (slip);
        r.stuck = false;
        return r;
    }

    /** Sliding with sign s: a = s·Δv > 0 solves a = s·freeSlip − Y·Fn·μ(a), i.e.
        a² + b a + c = 0 with b = v0 − af + Y Fn μd, c = v0 (Y Fn μs − af). */
    static bool slipSolution (float freeSlip, float Y, float Fn, float s, float& slipOut) noexcept
    {
        const float af = s * freeSlip;
        const float yf = Y * Fn;
        const float b = kV0 - af + yf * kMuDynamic;
        const float c = kV0 * (yf * kMuStatic - af);
        const float disc = b * b - 4.0f * c;
        if (disc < 0.0f)
            return false;
        // The larger root: the one that continues sliding (and the only positive one if c < 0).
        const float a = 0.5f * (-b + std::sqrt (disc));
        if (a <= 0.0f)
            return false;
        slipOut = s * a;
        return true;
    }
};
} // namespace ssn

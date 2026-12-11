// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Simd.h"

#include <array>
#include <cmath>

namespace ssn
{
/** Transposed direct-form-II biquad with RBJ designs and steady-state priming. */
struct Biquad
{
    float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
    float s1 = 0.0f, s2 = 0.0f;

    enum class Type { lowPass, highPass, bandPass, peak, lowShelf, highShelf };

    void design (Type type, double fs, double f, double q, double gainDb = 0.0) noexcept
    {
        const double w = 2.0 * 3.14159265358979323846 * f / fs;
        const double cw = std::cos (w), sw = std::sin (w), al = sw / (2.0 * q);
        double B0 = 1, B1 = 0, B2 = 0, A0 = 1, A1 = 0, A2 = 0;
        switch (type)
        {
            case Type::lowPass:  B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
            case Type::highPass: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break;
            case Type::bandPass: B0 = al; B1 = 0; B2 = -al; A0 = 1 + al; A1 = -2 * cw; A2 = 1 - al; break; // 0 dB peak
            case Type::peak:
            {
                const double A = std::pow (10.0, gainDb / 40.0);
                B0 = 1 + al * A; B1 = -2 * cw; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cw; A2 = 1 - al / A;
                break;
            }
            case Type::lowShelf:
            case Type::highShelf:
            {
                const double A = std::pow (10.0, gainDb / 40.0), sq = 2.0 * std::sqrt (A) * al;
                const double s = type == Type::lowShelf ? 1.0 : -1.0; // high shelf: mirror the (A − 1) terms
                B0 = A * ((A + 1) - s * (A - 1) * cw + sq);
                B1 = s * 2 * A * ((A - 1) - s * (A + 1) * cw);
                B2 = A * ((A + 1) - s * (A - 1) * cw - sq);
                A0 = (A + 1) + s * (A - 1) * cw + sq;
                A1 = -s * 2 * ((A - 1) + s * (A + 1) * cw);
                A2 = (A + 1) + s * (A - 1) * cw - sq;
                break;
            }
        }
        b0 = (float) (B0 / A0); b1 = (float) (B1 / A0); b2 = (float) (B2 / A0);
        a1 = (float) (A1 / A0); a2 = (float) (A2 / A0);
    }

    void reset() noexcept { s1 = s2 = 0.0f; }

    float process (float x) noexcept
    {
        const float y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        return y;
    }

    float dcGain() const noexcept { return (b0 + b1 + b2) / (1.0f + a1 + a2); }

    /** Shifts the state as if the input had always included a constant `delta`
        (so a step in a quasi-static input does not ring). Returns the output shift. */
    float primeDelta (float delta) noexcept
    {
        const float y = dcGain() * delta;
        const float d2 = b2 * delta - a2 * y;
        s2 += d2;
        s1 += b1 * delta - a1 * y + d2;
        return y;
    }
};
/** N biquads in parallel on one input, outputs summed: structure-of-arrays so the loop
    vectorises (used for the body's modal bank). Each filter's gain is folded into its
    numerator. Unused slots have zero coefficients. */
template <int N>
struct BiquadBank
{
    static constexpr size_t kSize = (N + 7) / 8 * 8;
    alignas (32) std::array<float, kSize> b0 {}, b1 {}, b2 {}, a1 {}, a2 {}, s1 {}, s2 {};

    void set (int i, const Biquad& q, float gain) noexcept
    {
        const auto n = (size_t) i;
        b0[n] = gain * q.b0;
        b1[n] = gain * q.b1;
        b2[n] = gain * q.b2;
        a1[n] = q.a1;
        a2[n] = q.a2;
    }

    void reset() noexcept
    {
        s1.fill (0.0f);
        s2.fill (0.0f);
    }

    float process (float x) noexcept
    {
        float* __restrict p1 = s1.data();
        float* __restrict p2 = s2.data();
        const float* __restrict c0 = b0.data();
        const float* __restrict c1 = b1.data();
        const float* __restrict c2 = b2.data();
        const float* __restrict d1 = a1.data();
        const float* __restrict d2 = a2.data();
        float sum = 0.0f;
        SSN_SIMD_REDUCE (sum)
        for (size_t i = 0; i < kSize; ++i)
        {
            const float y = c0[i] * x + p1[i];
            p1[i] = c1[i] * x - d1[i] * y + p2[i];
            p2[i] = c2[i] * x - d2[i] * y;
            sum += y;
        }
        return sum;
    }

    /** See Biquad::primeDelta; returns the summed output shift. */
    float primeDelta (float delta) noexcept
    {
        float sum = 0.0f;
        for (size_t i = 0; i < kSize; ++i)
        {
            const float den = 1.0f + a1[i] + a2[i];
            const float y = (den > 0.0f || den < 0.0f) ? (b0[i] + b1[i] + b2[i]) / den * delta : 0.0f;
            const float d = b2[i] * delta - a2[i] * y;
            s2[i] += d;
            s1[i] += b1[i] * delta - a1[i] * y + d;
            sum += y;
        }
        return sum;
    }
};
} // namespace ssn

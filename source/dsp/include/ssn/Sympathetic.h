// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Simd.h"
#include "ssn/StringPhysics.h"

#include <array>
#include <cmath>

namespace ssn
{
/** Sympathetic resonance of the strings that are not being played (Phase 4).

    Each silent open string is a bank of its first kModes partials (stiff-string frequencies,
    material T60), driven by the bridge force of the sounding strings; its own bridge force is
    returned and added to the drive of the body and the pickups. The input excludes this
    output, so the loop cannot run away. A string that starts sounding stops resonating here
    within ~50 ms (its physical model takes over).

    Each partial is a complex one-pole z ← r e^{jω} z + b x (exact frequency, no float
    coefficient trouble at high Q and low f), normalised to unit gain at resonance and scaled
    by the coupling.

    Real-time safe. */
class SympatheticStrings
{
public:
    static constexpr int kModes = 12;
    static constexpr int kTotal = kNumStrings * kModes; // 60 (the vector loop handles the tail)
    /** Coupling at level 1: a partial driven exactly at resonance settles at this fraction
        of the driving bridge force [est; calibrated in tests/test_Body.cpp]. */
    static constexpr float kCoupling = 2.0f;

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        re.fill (0.0f);
        im.fill (0.0f);
    }

    /** Tunes string s (open, i.e. not stopped, or `semitones` from open: the low extension's
        machine) for the material and tuning. */
    void configure (int s, const Material& mat, float a4Hz, int semitones = 0) noexcept
    {
        const auto f0 = (float) midiToHz (kOpenStringMidi[(size_t) s] + semitones, a4Hz);
        const float B = mat.inharmonicity[(size_t) s];
        for (int m = 0; m < kModes; ++m)
        {
            const auto n = (size_t) (s * kModes + m);
            const float mf = (float) (m + 1);
            const float f = mf * f0 * std::sqrt (1.0f + B * mf * mf);
            if (f > 0.45f * (float) fs)
            {
                rOpen[n] = 0.0f;
                c[n] = sn[n] = 0.0f;
                continue;
            }
            const float w = 2.0f * 3.14159265f * f / (float) fs;
            rOpen[n] = std::exp (-6.9078f / (mat.t60 (f, false) * (float) fs));
            c[n] = std::cos (w);
            sn[n] = std::sin (w);
        }
        applyDamping (s);
    }

    /** An absent string (the low B on a four-string bass) takes no drive and adds nothing. */
    void setPresent (int s, bool on) noexcept
    {
        if (present[(size_t) s] != on)
        {
            present[(size_t) s] = on;
            applyDamping (s);
        }
    }

    /** Enabled strings ring along; a disabled one decays with T60 ≈ 50 ms. */
    void setEnabled (int s, bool on) noexcept
    {
        if (enabled[(size_t) s] != on)
        {
            enabled[(size_t) s] = on;
            applyDamping (s);
        }
    }

    void setLevel (float linear) noexcept { level = linear; }

    float process (float drive) noexcept
    {
        if (level <= 0.0f)
        {
            // Off: the resonators are cleared (once), so raising the level later does not bring
            // back a tail that should long have died away.
            if (! cleared)
            {
                std::fill (re.begin(), re.end(), 0.0f);
                std::fill (im.begin(), im.end(), 0.0f);
                cleared = true;
            }
            return 0.0f;
        }
        cleared = false;
        const float x = drive * level * kCoupling;
        float* __restrict pr = re.data();
        float* __restrict pi = im.data();
        const float* __restrict rr = rc.data();
        const float* __restrict rs = rsn.data();
        const float* __restrict bb = b.data();
        float y = 0.0f;
        SSN_SIMD_REDUCE (y)
        for (int n = 0; n < kTotal; ++n)
        {
            // z ← r e^{jω} z + b x  (r folded into rc = r cos ω, rsn = r sin ω)
            const float a = rr[n] * pr[n] - rs[n] * pi[n] + bb[n] * x;
            const float i = rs[n] * pr[n] + rr[n] * pi[n];
            pr[n] = a;
            pi[n] = i;
            y += a;
        }
        return y;
    }

private:
    void applyDamping (int s) noexcept
    {
        const float rMute = std::exp (-6.9078f / (0.05f * (float) fs));
        for (int m = 0; m < kModes; ++m)
        {
            const auto n = (size_t) (s * kModes + m);
            if (rOpen[n] <= 0.0f || ! present[(size_t) s])
            {
                rc[n] = rsn[n] = b[n] = 0.0f;
                re[n] = im[n] = 0.0f;
                continue;
            }
            const float r = enabled[(size_t) s] ? rOpen[n] : std::fmin (rOpen[n], rMute);
            rc[n] = r * c[n];
            rsn[n] = r * sn[n];
            // Unit gain at resonance for the open string (kept when muting: the input is
            // the same, only the ring-out shortens).
            b[n] = 1.0f - rOpen[n];
        }
    }

    alignas (32) std::array<float, kTotal> re {}, im {}, rc {}, rsn {}, b {}, rOpen {}, c {}, sn {};
    std::array<bool, kNumStrings> enabled { true, true, true, true, true };
    std::array<bool, kNumStrings> present { true, true, true, true, false };
    double fs = 48000.0;
    float level = 1.0f;
    bool cleared = false;
};
} // namespace ssn

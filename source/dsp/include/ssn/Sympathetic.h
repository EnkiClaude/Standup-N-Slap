// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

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
        for (auto& s : strings)
            for (auto& m : s.modes)
                m.re = m.im = 0.0f;
    }

    /** Tunes string s (open, i.e. not stopped) for the material and tuning. */
    void configure (int s, const Material& mat, float a4Hz) noexcept
    {
        auto& st = strings[(size_t) s];
        const auto f0 = (float) midiToHz (kOpenStringMidi[(size_t) s], a4Hz);
        const float B = mat.inharmonicity[(size_t) s];
        for (int m = 0; m < kModes; ++m)
        {
            const float mf = (float) (m + 1);
            const float f = mf * f0 * std::sqrt (1.0f + B * mf * mf);
            auto& md = st.modes[(size_t) m];
            if (f > 0.45f * (float) fs)
            {
                md.rOpen = 0.0f;
                md.c = md.sn = md.b = 0.0f;
                continue;
            }
            const float w = 2.0f * 3.14159265f * f / (float) fs;
            md.rOpen = std::exp (-6.9078f / (mat.t60 (f, false) * (float) fs));
            md.c = std::cos (w);
            md.sn = std::sin (w);
            md.weight = 1.0f;
        }
        applyDamping (st);
    }

    /** Enabled strings ring along; a disabled one decays with T60 ≈ 50 ms. */
    void setEnabled (int s, bool enabled) noexcept
    {
        auto& st = strings[(size_t) s];
        if (st.enabled != enabled)
        {
            st.enabled = enabled;
            applyDamping (st);
        }
    }

    void setLevel (float linear) noexcept { level = linear; }

    float process (float drive) noexcept
    {
        if (level <= 0.0f)
            return 0.0f;
        const float x = drive * level * kCoupling;
        float y = 0.0f;
        for (auto& st : strings)
        {
            for (auto& m : st.modes)
            {
                // z ← r e^{jω} z + b x
                const float re = m.r * (m.c * m.re - m.sn * m.im) + m.b * x;
                const float im = m.r * (m.sn * m.re + m.c * m.im);
                m.re = re;
                m.im = im;
                y += m.weight * re;
            }
        }
        return y;
    }

private:
    struct Mode
    {
        float re = 0.0f, im = 0.0f;
        float r = 0.0f, rOpen = 0.0f, c = 1.0f, sn = 0.0f, b = 0.0f, weight = 0.0f;
    };
    struct String
    {
        std::array<Mode, kModes> modes {};
        bool enabled = true;
    };

    void applyDamping (String& st) noexcept
    {
        const float rMute = std::exp (-6.9078f / (0.05f * (float) fs));
        for (auto& m : st.modes)
        {
            if (m.rOpen <= 0.0f)
            {
                m.r = m.b = 0.0f;
                m.re = m.im = 0.0f;
                continue;
            }
            m.r = st.enabled ? m.rOpen : std::fmin (m.rOpen, rMute);
            // Unit gain at resonance for the open string (kept when muting: the input is
            // the same, only the ring-out shortens).
            m.b = 1.0f - m.rOpen;
        }
    }

    std::array<String, kNumStrings> strings {};
    double fs = 48000.0;
    float level = 1.0f;
};
} // namespace ssn

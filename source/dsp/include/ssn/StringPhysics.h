// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Tuning.h"

#include <array>
#include <cmath>

namespace ssn
{
/** Physical constants of the instrument (see docs/RESEARCH.md; [est] = estimate). */
inline constexpr float kScaleLength    = 1.05f;   ///< m, 3/4 bass [cited]
inline constexpr float kFingerboardEnd = 0.17f;   ///< m from the bridge [est]
inline constexpr float kNutGap         = 0.0008f; ///< m, string height over the board at the nut [est]

/** Upper limit of the tension-modulation factor ΔT/T. Both cores are sized for it (the FDTD
    grid has this much wave-speed headroom; modal recursions stay stable below 12 kHz at
    44.1 kHz). Only extreme pulls (> 4 cm) reach it. */
inline constexpr float kMaxTensionFactor = 0.25f;

/** Medium-setup action at the end of the fingerboard, E..G, B (m) [cited: G 6–7 mm … E
    9–10 mm; B est, following the trend]. */
inline constexpr std::array<float, kNumStrings> kActionMedium { 0.0095f, 0.0085f, 0.0075f, 0.0065f, 0.0105f };

enum class MaterialId { steel = 0, synthetic = 1, gut = 2 };

/** String material. T60(f) = t60Dc / (1 + (f / t60Fc)^t60P). */
struct Material
{
    const char* name;
    std::array<float, kNumStrings> tension;        ///< N [cited for steel and gut]
    std::array<float, kNumStrings> inharmonicity;  ///< B for the open string [corpus: median 1.4e-4]
    std::array<float, kNumStrings> axialStiffness; ///< EA (N), drives tension-modulation glide
    float t60Dc, t60Fc, t60P;
    float verticalT60Scale; ///< the polarisation perpendicular to the top decays faster
    float polDetuneCents;
    float collisionStiffness; ///< K, N/m^(alpha+1) per metre of fingerboard [est]
    float collisionAlpha;

    float t60 (float f, bool vertical) const noexcept
    {
        const float t = t60Dc / (1.0f + std::pow (f / t60Fc, t60P));
        return vertical ? t * verticalT60Scale : t;
    }
};

/** Presets. Axial stiffness falls towards the G string (thinner cores): the corpus shows a
    clear glide only on E (+10…28 cents), ≈ 0 on the others (research/data/REFERENCE_FINDINGS.md).
    The low B (last) [est]: tension as the E (five-string sets keep it even), inharmonicity
    and axial stiffness continuing the E…G trend. */
inline const Material& getMaterial (MaterialId id) noexcept
{
    static const Material steel {
        "Steel", { 324.0f, 314.0f, 304.0f, 299.0f, 326.0f }, { 1.0e-4f, 1.2e-4f, 1.5e-4f, 1.8e-4f, 0.9e-4f },
        { 1.6e5f, 0.9e5f, 0.55e5f, 0.35e5f, 2.4e5f }, 6.0f, 450.0f, 1.15f, 0.3f, 0.4f, 5.0e11f, 1.5f
    };
    // Fitted to the user-supplied walking-bass recording: steel-like low end, steep HF loss.
    static const Material synthetic {
        "Synthetic", { 240.0f, 235.0f, 228.0f, 220.0f, 242.0f }, { 1.2e-4f, 1.4e-4f, 1.8e-4f, 2.2e-4f, 1.1e-4f },
        { 0.9e5f, 0.55e5f, 0.35e5f, 0.22e5f, 1.3e5f }, 5.0f, 160.0f, 1.8f, 0.3f, 0.6f, 2.0e11f, 1.5f
    };
    static const Material gut {
        "Gut", { 161.0f, 158.0f, 155.0f, 145.0f, 163.0f }, { 5.0e-5f, 8.0e-5f, 2.0e-4f, 3.0e-4f, 4.0e-5f },
        { 6.0e4f, 3.5e4f, 2.2e4f, 1.4e4f, 8.5e4f }, 2.5f, 120.0f, 1.5f, 0.35f, 0.8f, 1.0e11f, 1.5f
    };
    switch (id)
    {
        case MaterialId::synthetic: return synthetic;
        case MaterialId::gut:       return gut;
        case MaterialId::steel:     break;
    }
    return steel;
}

/** One string stopped at a (possibly fractional, for glides) number of semitones. */
struct StringSetup
{
    int stringIndex = 1;
    float semitones = 0.0f;
    const Material* material = &getMaterial (MaterialId::steel);
    float actionScale = 0.8f;     ///< × medium action
    float a4Hz = 440.0f;
    float fingerDamping = 5.0f;   ///< 1/s added decay rate at a stopping fingertip (≈ 0 at the nut)
    float contactStiffnessScale = 1.0f; ///< × material collision stiffness ("click brightness")
    /** N·s/m² while touching the board (wood loss) [est: fitted so snaps give 2–3 impacts
        within 20 dB over ≈ 25–40 ms, as the corpus snaps do]. */
    float contactDamping = 1200.0f;

    float openF0() const noexcept { return (float) midiToHz (kOpenStringMidi[(size_t) stringIndex], a4Hz); }
    float f0() const noexcept { return openF0() * std::pow (2.0f, semitones / 12.0f); }
    float length() const noexcept { return kScaleLength * std::pow (2.0f, -semitones / 12.0f); }
    float tension() const noexcept { return material->tension[(size_t) stringIndex]; }
    float waveSpeed() const noexcept { return 2.0f * kScaleLength * openF0(); }
    float linearDensity() const noexcept { const float c = waveSpeed(); return tension() / (c * c); }
    float axialStiffness() const noexcept { return material->axialStiffness[(size_t) stringIndex]; }

    /** B scales as 1/L²: shorter stopped strings are relatively stiffer. */
    float inharmonicity() const noexcept
    {
        const float r = kScaleLength / length();
        return material->inharmonicity[(size_t) stringIndex] * r * r;
    }

    /** Extra decay rate (1/s) from the soft stopping fingertip; rises with frequency. The
        user recording shows stopped notes decaying ~5× faster than the open string. */
    float stopDamping (float f) const noexcept
    {
        const float stopped = std::fmin (std::fmax (semitones / 0.5f, 0.0f), 1.0f);
        return stopped * fingerDamping * (1.0f + f / 1000.0f);
    }

    /** String-to-board distance at x (m from the bridge); negative = no board there. */
    float gap (float x) const noexcept
    {
        if (x < kFingerboardEnd)
            return -1.0f;
        // On an extension (semitones < 0) the board ends at the nut; past it, over the scroll,
        // there is nothing to hit.
        const float end = std::fmin (length(), kScaleLength);
        if (x > end + 1.0e-4f)
            return -1.0f;
        const float gEnd = kActionMedium[(size_t) stringIndex] * actionScale;
        const float gFar = semitones < 0.5f ? kNutGap : 0.0f;
        const float span = std::fmax (end - kFingerboardEnd, 1.0e-4f);
        const float frac = std::fmin (std::fmax ((x - kFingerboardEnd) / span, 0.0f), 1.0f);
        return gEnd + (gFar - gEnd) * frac;
    }
};

/** A pluck: initial displacement shape (triangle at `position`, smoothed by a finger of
    `width`), finite release time, split between the two polarisations. */
struct PluckParams
{
    float position     = 0.34f;  ///< m from the bridge (absolute: the right hand stays put)
    float width        = 0.04f;  ///< m
    float releaseTime  = 0.004f; ///< s
    float amplitude    = 0.005f; ///< m, peak displacement
    float verticalFraction = 0.15f; ///< 0 = parallel to the top (jazz pizz) … 1 = pulled off the board
    float retain       = 0.2f;   ///< how much of the previous vibration survives a re-pluck
};

/** Modal coefficient of the pluck shape for mode m (1-based), unit peak height:
    triangle → 2L²/(m²π² p (L−p)) sin(mπp/L); smoothed by a raised-cosine (Hann) finger of
    total width w → sin z / (z (1 − (z/π)²)), z = mπw/(2L) (same shape as the Phase 1
    prototypes, research/prototypes/common.py pluck_shape); release → 1st-order low-pass. */
inline float pluckModeCoefficient (int m, float L, const PluckParams& p, float modeFreq) noexcept
{
    constexpr float pi = 3.14159265358979f;
    const float pos = std::fmin (std::fmax (p.position, 0.02f * L), 0.8f * L);
    const float mf = (float) m;
    float c = 2.0f * L * L / (mf * mf * pi * pi * pos * (L - pos)) * std::sin (mf * pi * pos / L);
    const float z = mf * pi * p.width / (2.0f * L);
    if (z > 1.0e-6f)
    {
        const float d = 1.0f - (z / pi) * (z / pi);
        c *= std::abs (d) < 1.0e-4f ? 0.5f : std::sin (z) / (z * d);
    }
    const float fr = 1.0f / (pi * std::fmax (p.releaseTime, 1.0e-5f));
    return c / std::sqrt (1.0f + (modeFreq / fr) * (modeFreq / fr));
}
} // namespace ssn

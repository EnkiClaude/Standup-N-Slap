// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/StringPhysics.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
/** Right-hand techniques that start a note (docs/PLAN.md §3.2). Arco, spiccato and tremolo
    are bowed (BowFriction), col legno is struck with the stick; the Standard engine only (the
    Eco engine plucks them). */
enum class Articulation { pizz = 0, thumb, slap, snap, ghost, arco, spiccato, tremolo, colLegno, count };

/** Whether the bow draws the string (arco, spiccato, tremolo). */
inline constexpr bool isBowed (Articulation a) noexcept
{
    return a == Articulation::arco || a == Articulation::spiccato || a == Articulation::tremolo;
}

inline const char* articulationName (Articulation a) noexcept
{
    switch (a)
    {
        case Articulation::pizz:  return "Pizz";
        case Articulation::thumb: return "Thumb";
        case Articulation::slap:  return "Slap";
        case Articulation::snap:  return "Snap";
        case Articulation::ghost: return "Ghost";
        case Articulation::arco:  return "Arco";
        case Articulation::spiccato: return "Spiccato";
        case Articulation::tremolo: return "Tremolo";
        case Articulation::colLegno: return "Col legno";
        case Articulation::count: break;
    }
    return "?";
}

/** User-facing shaping shared by the exciters. */
struct ExciterSettings
{
    float pluckPosition = 0.40f; ///< m from the bridge (pizz / thumb / ghost)
    float fingerWidth   = 0.04f; ///< m
    float releaseTime   = 0.0012f; ///< s (pizz); fitted to the corpus attack centroid (Phase 4)
    float pluckAngle    = 0.15f; ///< vertical fraction of a soft pizz
    float pullHeight    = 1.0f;  ///< × slap / snap pull height
    float ghostT60      = 0.06f; ///< s
};

struct Excitation
{
    PluckParams pluck;
    float muteSigma = 0.0f; ///< damping applied right after the pluck (ghost notes), 1/s
};

/** Finger release time against velocity, × the Attack Softness setting: a soft pluck rolls off
    the pad slowly, a hard one snaps off the tip. 1 at velocity 0.8. Fitted to the two-dynamic
    corpus pizz (VSCO 2 CE, same notes soft and loud): about 4 ms at 0.35 and 1 ms at 0.85, which
    gives the measured darkening of soft notes (docs/design/velocity-tone.md). */
inline float releaseByVelocity (float v) noexcept { return std::exp (2.67f * (0.8f - std::max (v, 0.2f))); }

/** Velocity (0..1) → physical excitation. Values follow the Phase 1 prototypes
    (research/prototypes/common.py), which were checked against the reference corpus. */
inline Excitation makeExcitation (Articulation a, float v, const ExciterSettings& s) noexcept
{
    v = std::clamp (v, 0.0f, 1.0f);
    Excitation e;
    auto& p = e.pluck;
    auto setHV = [&p] (float h, float vert) {
        p.amplitude = std::sqrt (h * h + vert * vert);
        p.verticalFraction = p.amplitude > 0.0f ? vert / p.amplitude : 0.0f;
    };

    switch (a)
    {
        case Articulation::thumb:
        {
            // Wider, softer, slower; the thumb presses down a little more.
            p.position = std::max (0.2f, s.pluckPosition - 0.08f);
            p.width = std::min (0.12f, s.fingerWidth * 1.8f);
            p.releaseTime = 2.3f * s.releaseTime * releaseByVelocity (v);
            const float amp = 0.002f + 0.007f * std::pow (v, 1.3f);
            const float vf = std::min (1.0f, s.pluckAngle + 0.15f);
            setHV (amp * std::sqrt (1.0f - vf * vf), amp * vf);
            p.retain = 0.25f;
            break;
        }
        case Articulation::slap:
            // Pulled away from the board past the action and let go: it snaps back into the board.
            p.position = 0.26f;
            p.width = 0.025f;
            p.releaseTime = 0.0008f;
            setHV (0.002f, (0.008f + 0.017f * v) * s.pullHeight);
            p.retain = 0.1f; // the slapping hand grabs the string
            break;
        case Articulation::snap:
            // Bartók: bigger pull, sharper release.
            p.position = 0.30f;
            p.width = 0.02f;
            p.releaseTime = 0.0005f;
            setHV (0.001f, (0.015f + 0.02f * v) * s.pullHeight);
            p.retain = 0.1f;
            break;
        case Articulation::pizz:
        case Articulation::ghost:
        case Articulation::arco: // the bowed and struck techniques only reach here as a fallback pluck
        case Articulation::spiccato:
        case Articulation::tremolo:
        case Articulation::colLegno:
        case Articulation::count:
        {
            p.position = s.pluckPosition;
            p.width = s.fingerWidth * (1.3f - 0.9f * v); // harder = more fingertip, less pad
            p.releaseTime = s.releaseTime * releaseByVelocity (v);
            const float amp = 0.0015f + 0.0065f * std::pow (v, 1.3f); // ≈ 2–8 mm
            // Hard pizz pulls the string a little towards the player too: buzz on hard attacks.
            const float vf = std::min (1.0f, s.pluckAngle + 0.25f * v * v * v);
            setHV (amp * std::sqrt (1.0f - vf * vf), amp * vf);
            p.retain = 0.2f;
            if (a == Articulation::ghost)
            {
                p.amplitude *= 0.6f;
                e.muteSigma = 6.9078f / std::max (s.ghostT60, 0.01f);
            }
            break;
        }
    }
    return e;
}

/** Hand-slap timbres [est; RESEARCH §2.2 B]: which part of the hand hits the strings. */
enum class HandPart { palm = 0, fingers, heel };

struct HandSlapSpec
{
    float position, width;     ///< m from the bridge
    float forceMin, forceMax;  ///< N, peak of the half-sine push, by velocity
    float duration;            ///< s
    float muteDelay, muteT60;  ///< s
    float clackLo, clackHi;    ///< Hz, skin-on-wood noise band
    float clackDecay;          ///< s
    float thumpHz, thumpLevel; ///< low "thud" of the hand, relative to the clack
};

inline HandSlapSpec handSlapSpec (HandPart part) noexcept
{
    switch (part)
    {
        case HandPart::fingers: return { 0.30f, 0.05f, 8.0f, 28.0f, 0.005f, 0.008f, 0.03f, 1500.0f, 6500.0f, 0.003f, 120.0f, 0.3f };
        case HandPart::heel:    return { 0.36f, 0.06f, 12.0f, 40.0f, 0.008f, 0.012f, 0.05f, 600.0f, 3000.0f, 0.005f, 80.0f, 0.8f };
        case HandPart::palm:    break;
    }
    return { 0.33f, 0.09f, 10.0f, 40.0f, 0.007f, 0.010f, 0.04f, 900.0f, 5000.0f, 0.004f, 95.0f, 0.5f };
}
} // namespace ssn

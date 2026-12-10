// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"
#include "ssn/Exciters.h"

#include <cstdint>

namespace ssn
{
/** Procedural skin-on-wood "clack" of a hand slap: the part the string model cannot make
    (the hand hitting the fingerboard itself). Band-passed noise burst with a fast attack and
    a few-ms decay, plus a short low thump [RESEARCH §2.2 B, est]. Several can overlap. */
class HandSlapNoise
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        env = attack = thumpEnv = 0.0f;
        bp1.reset();
        bp2.reset();
    }

    void trigger (const HandSlapSpec& spec, float level) noexcept
    {
        const double fc = std::sqrt ((double) spec.clackLo * spec.clackHi);
        const double q = fc / (double) (spec.clackHi - spec.clackLo);
        bp1.design (Biquad::Type::bandPass, fs, std::min (fc, 0.45 * fs), q);
        bp2.design (Biquad::Type::bandPass, fs, std::min (fc, 0.45 * fs), q);
        decay = (float) std::exp (-1.0 / (spec.clackDecay * fs));
        attackCoef = (float) std::exp (-1.0 / (0.0003 * fs));
        thumpDecay = (float) std::exp (-1.0 / (0.012 * fs));
        thumpW = (float) (2.0 * 3.141592653589793 * spec.thumpHz / fs);
        thumpLevel = spec.thumpLevel;
        thumpPhase = 0.0f;
        env = level;
        attack = 1.0f;
        thumpEnv = level;
    }

    float process() noexcept
    {
        if (env < 1.0e-7f && thumpEnv < 1.0e-7f)
            return 0.0f;
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        const float noise = (float) (int32_t) seed * (1.0f / 2147483648.0f);
        const float shaped = env * (1.0f - attack);
        env *= decay;
        attack *= attackCoef;
        // ×3: the two band-passes take most of the white-noise power away.
        float y = 3.0f * bp2.process (bp1.process (noise * shaped));
        y += thumpLevel * thumpEnv * std::sin (thumpPhase);
        thumpPhase += thumpW;
        thumpEnv *= thumpDecay;
        return y;
    }

private:
    double fs = 48000.0;
    Biquad bp1, bp2;
    float env = 0.0f, attack = 0.0f, decay = 0.0f, attackCoef = 0.0f;
    float thumpEnv = 0.0f, thumpDecay = 0.0f, thumpW = 0.0f, thumpPhase = 0.0f, thumpLevel = 0.0f;
    uint32_t seed = 0x9e3779b9u;
};

/** Contact (fingerboard) pickup in the style of a K&K / Shadow slap pickup: the board
    contact force, high-passed and voiced at 4 kHz. Used to audit click spectra. */
class FingerboardPickup
{
public:
    void prepare (double fs) noexcept
    {
        hp.design (Biquad::Type::highPass, fs, 2000.0, 0.7071);
        voice.design (Biquad::Type::bandPass, fs, std::min (4000.0, 0.45 * fs), 1.5);
        reset();
    }
    void reset() noexcept
    {
        hp.reset();
        voice.reset();
    }
    float process (float contact) noexcept
    {
        const float y = hp.process (contact);
        return y + 0.7f * voice.process (y);
    }

private:
    Biquad hp, voice;
};
} // namespace ssn

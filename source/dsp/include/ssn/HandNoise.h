// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace ssn
{
/** Small white-noise source (xorshift32), deterministic for a given seed. */
struct NoiseSource
{
    uint32_t seed = 0x2545f491u;
    float next() noexcept
    {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return (float) (int32_t) seed * (1.0f / 2147483648.0f);
    }
};

/** Short left/right-hand noises the string model cannot make: the finger tapping the board
    (hammer-on), lifting off the string (release noise), the plucking finger landing on the
    next string (rest-stroke follow-through). Band-passed noise with an exponential decay plus
    an optional low thump [est; PLAN §4.2]. A small pool so they can overlap. */
class NoiseBursts
{
public:
    struct Spec
    {
        float centreHz = 1500.0f, q = 1.2f; ///< noise band
        float decay = 0.006f;               ///< s, noise decay time constant
        float thumpHz = 0.0f, thumpLevel = 0.0f, thumpDecay = 0.01f;
    };

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        reset();
    }

    void reset() noexcept
    {
        for (auto& v : voices)
            v = {};
    }

    void trigger (const Spec& s, float level) noexcept
    {
        if (level <= 0.0f)
            return;
        // Take a free voice, else the quietest one.
        Voice* target = &voices[0];
        for (auto& v : voices)
        {
            if (v.level() < target->level())
                target = &v;
        }
        auto& v = *target;
        const double fc = std::fmin ((double) s.centreHz, 0.45 * fs);
        v.bp.design (Biquad::Type::bandPass, fs, fc, s.q);
        v.bp.reset();
        v.env = level;
        v.decay = (float) std::exp (-1.0 / (s.decay * fs));
        v.thump = level * s.thumpLevel;
        v.thumpDecay = (float) std::exp (-1.0 / (std::fmax (s.thumpDecay, 1.0e-4f) * fs));
        v.thumpW = (float) (2.0 * 3.141592653589793 * s.thumpHz / fs);
        v.phase = 0.0f;
    }

    float process() noexcept
    {
        float y = 0.0f;
        for (auto& v : voices)
        {
            if (v.level() < 1.0e-7f)
                continue;
            y += 2.5f * v.bp.process (noise.next() * v.env);
            y += v.thump * std::sin (v.phase);
            v.phase += v.thumpW;
            if (v.phase > 6.2831853f)
                v.phase -= 6.2831853f;
            v.env *= v.decay;
            v.thump *= v.thumpDecay;
        }
        return y;
    }

private:
    struct Voice
    {
        Biquad bp;
        float env = 0.0f, decay = 0.0f, thump = 0.0f, thumpDecay = 0.0f, thumpW = 0.0f, phase = 0.0f;
        float level() const noexcept { return env + std::fabs (thump); }
    };
    std::array<Voice, 6> voices;
    NoiseSource noise;
    double fs = 48000.0;
};

/** Winding squeak of a slide: the stopping finger rubbing across the string's outer winding
    excites the string's surface ridges at f = finger speed / winding pitch. Band-passed noise
    whose centre follows the finger speed, plus a little broadband rub, level ∝ speed
    [est; PLAN §4.2, RESEARCH §2.4]. One per string. */
class SlideSqueak
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        rub.design (Biquad::Type::bandPass, fs, std::fmin (900.0, 0.45 * fs), 0.7);
        reset();
    }

    void reset() noexcept
    {
        bp1.reset();
        bp2.reset();
        rub.reset();
        level = 0.0f;
        lastHz = -1.0f;
        counter = 0;
    }

    /** speed: finger speed along the string, m/s (signed or not). windingPitch in m. */
    void setSpeed (float speed, float windingPitch, float materialLevel) noexcept
    {
        target = std::fmin (std::fabs (speed), 4.0f) * materialLevel;
        hz = std::fabs (speed) / std::fmax (windingPitch, 1.0e-4f);
    }

    float process() noexcept
    {
        level += 0.003f * (target - level); // ≈ 7 ms smoothing at 48 kHz
        if (level < 1.0e-6f && target <= 0.0f)
            return 0.0f;
        if (++counter >= 32 || lastHz < 0.0f)
        {
            counter = 0;
            const float f = std::fmin (std::fmax (hz, 200.0f), (float) (0.45 * fs));
            if (std::fabs (f - lastHz) > 0.01f * f)
            {
                bp1.design (Biquad::Type::bandPass, fs, f, 4.0);
                bp2.design (Biquad::Type::bandPass, fs, f, 4.0);
                lastHz = f;
            }
        }
        const float n = noise.next();
        return level * (4.0f * bp2.process (bp1.process (n)) + 0.3f * rub.process (n));
    }

private:
    Biquad bp1, bp2, rub;
    NoiseSource noise { 0x1234567u };
    double fs = 48000.0;
    float level = 0.0f, target = 0.0f, hz = 1000.0f, lastHz = -1.0f;
    int counter = 0;
};
} // namespace ssn

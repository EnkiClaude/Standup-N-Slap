// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
struct PreampSettings
{
    float lowDb = 0.0f;      ///< low shelf at 80 Hz
    float midDb = 0.0f;      ///< peak, Q 0.9
    float midHz = 700.0f;
    float highDb = 0.0f;     ///< high shelf at 4 kHz
    float compression = 0.0f; ///< 0..1: amount of levelling (ratio 1 → 4)
};

/** Preamp after the pickup blend: three-band EQ, a gentle RMS leveller (as most recorded
    upright is compressed), output gain and a soft ceiling that only acts within 2 dB of full
    scale. Parameter changes recompute coefficients only when a value changes; the filter
    state is kept (the EQ is low-Q, so this does not click audibly). Every band runs even when
    flat, and the leveller's envelope follows even at 0 compression, so neither resumes from
    stale state when it is turned back up. */
class Preamp
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        designEq();
        reset();
        // Leveller: 10 ms attack, 120 ms release on the squared signal.
        aAtt = std::exp (-1.0f / (0.010f * (float) fs));
        aRel = std::exp (-1.0f / (0.120f * (float) fs));
        compCoef = 1.0f - std::exp (-1.0f / (0.010f * (float) fs));
    }

    void reset() noexcept
    {
        low.reset();
        mid.reset();
        high.reset();
        env = 0.0f;
        comp = set.compression;
    }

    void setSettings (const PreampSettings& s) noexcept
    {
        auto differs = [] (float a, float b) { return std::abs (a - b) > 1.0e-5f; };
        const bool eq = differs (s.lowDb, set.lowDb) || differs (s.midDb, set.midDb) || differs (s.midHz, set.midHz)
                        || differs (s.highDb, set.highDb);
        set = s;
        if (eq)
            designEq();
    }

    float process (float x) noexcept
    {
        // Every band runs so its state stays current, but a flat one passes its input on
        // unchanged (a flat biquad is not bit-exact on every platform).
        auto band = [] (Biquad& f, float in, float db) {
            const float y = f.process (in);
            return std::abs (db) > kFlatDb ? y : in;
        };
        x = band (low, x, set.lowDb);
        x = band (mid, x, set.midDb);
        x = band (high, x, set.highDb);
        const float p = x * x;
        env = p > env ? aAtt * env + (1.0f - aAtt) * p : aRel * env + (1.0f - aRel) * p;
        // The amount glides (10 ms), so automating it neither clicks nor zips.
        comp += compCoef * (set.compression - comp);
        if (set.compression <= 0.0f && comp < 1.0e-4f)
            comp = 0.0f;
        if (comp > 0.0f)
        {
            const float levelDb = 10.0f * std::log10 (env + 1.0e-12f);
            const float ratio = 1.0f + 3.0f * comp;
            const float over = levelDb - kThresholdDb;
            // Soft knee of 6 dB.
            float gr = 0.0f;
            if (over > 3.0f)
                gr = over * (1.0f - 1.0f / ratio);
            else if (over > -3.0f)
                gr = (1.0f - 1.0f / ratio) * (over + 3.0f) * (over + 3.0f) / 12.0f;
            const float makeup = kMakeupPerAmount * comp;
            x *= std::pow (10.0f, (makeup - gr) / 20.0f);
        }
        return x;
    }

    /** Soft ceiling: identity below kKnee, smoothly approaching ±1. */
    static float ceiling (float x) noexcept
    {
        const float a = std::abs (x);
        if (a <= kKnee)
            return x;
        const float y = kKnee + (1.0f - kKnee) * std::tanh ((a - kKnee) / (1.0f - kKnee));
        return std::copysign (y, x);
    }

    static constexpr float kThresholdDb = -24.0f; ///< RMS (dBFS) where levelling starts
    static constexpr float kMakeupPerAmount = 6.0f; ///< dB of make-up gain at compression = 1
    static constexpr float kKnee = 0.8f;           ///< −1.9 dBFS
    static constexpr float kFlatDb = 0.01f;        ///< EQ bands within this pass their input on

private:
    void designEq() noexcept
    {
        low.design (Biquad::Type::lowShelf, fs, 80.0, 0.7071, set.lowDb);
        mid.design (Biquad::Type::peak, fs, std::clamp ((double) set.midHz, 50.0, 0.4 * fs), 0.9, set.midDb);
        high.design (Biquad::Type::highShelf, fs, std::min (4000.0, 0.4 * fs), 0.7071, set.highDb);
    }

    PreampSettings set;
    Biquad low, mid, high;
    double fs = 48000.0;
    float env = 0.0f, aAtt = 0.0f, aRel = 0.0f, comp = 0.0f, compCoef = 1.0f;
};
} // namespace ssn

// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"

#include <array>
#include <cmath>

namespace ssn
{
struct MicSettings
{
    /** −1 f-hole … 0 bridge (as fitted) … +1 end of the fingerboard. */
    float position = 0.0f;
    /** m from the instrument; the body fit corresponds to kReferenceDistance. */
    float distance = 0.3f;
};

/** Microphone placement on top of the fitted body (Phase 6, docs/design/body-pickups.md §Mic).

    The body model is fitted to recordings made with a microphone roughly in front of the
    bridge, so the default placement (bridge, 0.3 m) is an exact bypass. The other placements
    are relative to it:
    - **Position** [est, recording-engineering practice]:
      - toward the f-hole: more air-mode low end (low shelf +4 dB at 180 Hz), less finger
        detail (−3 dB above 2.5 kHz), click −30 %;
      - toward the fingerboard end: less low end (−3 dB), more finger and fingerboard
        detail (+2.5 dB at 3 kHz), click +60 %, finger noises +40 %.
    - **Distance**:
      - cardioid proximity effect, 0.5 + 0.5 √(1 + 1/(kr)²), evaluated at 80 Hz, as a low shelf
        at 120 Hz relative to the reference distance;
      - plus the floor reflection beyond what the reference already contains. Mic and bridge
        are at the same height h; the reflected path is √(d² + 4h²), the gain is
        R (d/r − d₀/r₀), and the reflection is darkened by a 4 kHz low-pass.
    The direct level does not follow 1/r: distance changes the tone, Mic Level sets the level. */
class MicModel
{
public:
    static constexpr float kReferenceDistance = 0.3f;
    static constexpr float kMinDistance = 0.05f, kMaxDistance = 2.0f;
    static constexpr float kSourceHeight = 0.95f;    ///< m, bridge (and mic) above the floor [est]
    static constexpr float kFloorReflection = 0.8f;  ///< pressure reflection coefficient of a stage floor [est]
    static constexpr float kSpeedOfSound = 343.0f;

    void prepare (double fs) noexcept
    {
        sampleRate = fs;
        reflLp.design (Biquad::Type::lowPass, fs, 4000.0, 0.7071);
        smooth = (float) std::exp (-1.0 / (0.05 * fs));
        configured = false;
        setSettings (settings);
        delay = targetDelay;
        reset();
    }

    void reset() noexcept
    {
        for (auto* b : { &lowShelf, &highShelf, &presence, &proximity, &reflLp })
            b->reset();
        line.fill (0.0f);
        writePos = 0;
        delay = targetDelay;
    }

    void setSettings (const MicSettings& s) noexcept
    {
        const float pos = std::fmin (1.0f, std::fmax (-1.0f, s.position));
        const float dist = std::fmin (kMaxDistance, std::fmax (kMinDistance, s.distance));
        if (configured && std::abs (pos - settings.position) < 1.0e-4f && std::abs (dist - settings.distance) < 1.0e-4f)
            return;
        configured = true;
        settings = { pos, dist };

        const float toHole = std::fmax (0.0f, -pos), toNeck = std::fmax (0.0f, pos);
        const double lowDb = 4.0 * toHole - 3.0 * toNeck;
        const double highDb = -3.0 * toHole;
        const double presenceDb = 2.5 * toNeck;
        clickGain = 1.0f - 0.3f * toHole + 0.6f * toNeck;
        noiseGain = 1.0f - 0.2f * toHole + 0.4f * toNeck;
        const double proxDb = std::fmin (12.0, std::fmax (-6.0, proximityDb (dist) - proximityDb (kReferenceDistance)));

        redesign (lowShelf, Biquad::Type::lowShelf, 180.0, 0.7071, lowDb);
        redesign (highShelf, Biquad::Type::highShelf, 2500.0, 0.7071, highDb);
        redesign (presence, Biquad::Type::peak, 3000.0, 0.8, presenceDb);
        redesign (proximity, Biquad::Type::lowShelf, 120.0, 0.7071, proxDb);

        const auto reflected = [] (float d) { return std::sqrt (d * d + 4.0f * kSourceHeight * kSourceHeight); };
        const float r = reflected (dist), r0 = reflected (kReferenceDistance);
        reflGain = kFloorReflection * std::fmax (0.0f, dist / r - kReferenceDistance / r0);
        targetDelay = (float) ((r - dist) / kSpeedOfSound * sampleRate);
        targetDelay = std::fmin ((float) kLineSize - 2.0f, std::fmax (1.0f, targetDelay));

        neutral = std::abs (lowDb) + std::abs (highDb) + std::abs (presenceDb) + std::abs (proxDb) < 1.0e-6
                  && reflGain <= 0.0f;
    }

    const MicSettings& getSettings() const noexcept { return settings; }
    bool isNeutral() const noexcept { return neutral; }

    /** body: the radiated body sound; click: neck / fingerboard radiation; noises: hand and
        finger noises. Returns the microphone signal. */
    float process (float body, float click, float noises) noexcept
    {
        // The filters run even when neutral, so leaving the default placement does not start
        // them from zero (a click); the neutral output is the exact bypass.
        float x = presence.process (highShelf.process (lowShelf.process (body)));
        x += clickGain * click + noiseGain * noises;
        x = proximity.process (x);

        // Floor reflection (fractional delay, smoothed so a distance change does not click).
        line[(size_t) writePos] = x;
        delay = targetDelay + smooth * (delay - targetDelay);
        float rp = (float) writePos - delay;
        if (rp < 0.0f)
            rp += (float) kLineSize;
        const int i0 = (int) rp;
        const float fr = rp - (float) i0;
        const float a = line[(size_t) i0], b = line[(size_t) ((i0 + 1) & (kLineSize - 1))];
        const float refl = reflLp.process (a + fr * (b - a));
        writePos = (writePos + 1) & (kLineSize - 1);
        return neutral ? body + click + noises : x + reflGain * refl;
    }

    /** Cardioid proximity gain at 80 Hz, dB re far field. */
    static double proximityDb (double distance) noexcept
    {
        const double kr = 2.0 * 3.14159265358979323846 * 80.0 / kSpeedOfSound * distance;
        return 20.0 * std::log10 (0.5 + 0.5 * std::sqrt (1.0 + 1.0 / (kr * kr)));
    }

private:
    void redesign (Biquad& b, Biquad::Type t, double f, double q, double db) noexcept
    {
        const float s1 = b.s1, s2 = b.s2; // keep the state: settings move slowly
        b.design (t, sampleRate, f, q, db);
        b.s1 = s1;
        b.s2 = s2;
    }

    static constexpr int kLineSize = 2048; // ≥ 1.9 m of extra path at 192 kHz (1060 samples)
    std::array<float, kLineSize> line {};
    int writePos = 0;
    float delay = 1.0f, targetDelay = 1.0f, smooth = 0.0f;
    Biquad lowShelf, highShelf, presence, proximity, reflLp;
    MicSettings settings;
    double sampleRate = 48000.0;
    float clickGain = 1.0f, noiseGain = 1.0f, reflGain = 0.0f;
    bool neutral = true, configured = false;
};
} // namespace ssn

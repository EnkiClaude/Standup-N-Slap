// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BodyModel.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
void BodyModel::prepare (double fs) noexcept
{
    sampleRate = fs;
    const double fMax = 0.45 * fs;
    Biquad q;
    q.design (Biquad::Type::bandPass, fs, kBridgeHillHz, kBridgeHillQ);
    modes.set (0, q, kBridgeHillGain);
    for (size_t i = 0; i < kLowModes.size(); ++i)
    {
        q.design (Biquad::Type::bandPass, fs, kLowModes[i].f, kLowModes[i].q);
        modes.set (1 + (int) i, q, kLowModes[i].gain);
    }
    for (size_t i = 0; i < kTailModes.size(); ++i)
    {
        // At low sample rates the top modes would alias: drop them rather than fold them down.
        const bool fits = kTailModes[i].f < fMax;
        q.design (Biquad::Type::bandPass, fs, std::min ((double) kTailModes[i].f, fMax), kTailModes[i].q);
        modes.set (1 + kNumLowModes + (int) i, q, fits ? kTailModes[i].gain : 0.0f);
    }
    hp1.design (Biquad::Type::highPass, fs, kRadiationHighPassHz, 0.5412); // 4th-order Butterworth
    hp2.design (Biquad::Type::highPass, fs, kRadiationHighPassHz, 1.3066);
    floorShelf.design (Biquad::Type::lowShelf, fs, 120.0, 0.7071, floorDb);
    // The neck radiates the contact force poorly at low frequencies (4th-order high-pass at 1.6 kHz).
    neckHp1.design (Biquad::Type::highPass, fs, 1600.0, 0.5412);
    neckHp2.design (Biquad::Type::highPass, fs, 1600.0, 1.3066);
    for (size_t i = 0; i < kNeckModes.size(); ++i)
    {
        q.design (Biquad::Type::bandPass, fs, std::min ((double) kNeckModes[i].f, fMax), kNeckModes[i].q);
        neckModes.set ((int) i, q, kNeckModes[i].gain);
    }
    reset();
}

void BodyModel::setFloorDb (float db) noexcept
{
    if (std::abs (db - floorDb) < 1.0e-4f)
        return;
    floorDb = db;
    // Coefficient change only; the state carries over (a small step, not a click at these Qs).
    const float s1 = floorShelf.s1, s2 = floorShelf.s2;
    floorShelf.design (Biquad::Type::lowShelf, sampleRate, 120.0, 0.7071, floorDb);
    floorShelf.s1 = s1;
    floorShelf.s2 = s2;
}

void BodyModel::reset() noexcept
{
    modes.reset();
    neckModes.reset();
    for (auto* b : { &hp1, &hp2, &floorShelf, &neckHp1, &neckHp2 })
        b->reset();
}

BodyModel::Output BodyModel::process (float drive, float contact) noexcept
{
    float y = modes.process (drive);
    y = floorShelf.process (hp2.process (hp1.process (y)));

    const float c = neckHp2.process (neckHp1.process (contact));
    const float neck = neckModes.process (c);
    return { y, kNeckGain * neckLevel * neck };
}

void BodyModel::primeDelta (float delta) noexcept
{
    // Band-pass filters have no DC gain, but priming keeps their state consistent.
    const float sum = modes.primeDelta (delta);
    floorShelf.primeDelta (hp2.primeDelta (hp1.primeDelta (sum)));
}
} // namespace ssn

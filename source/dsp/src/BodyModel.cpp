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
    for (size_t i = 0; i < lowModes.size(); ++i)
        lowModes[i].design (Biquad::Type::bandPass, fs, kLowModes[i].f, kLowModes[i].q);
    for (size_t i = 0; i < tailModes.size(); ++i)
    {
        // At low sample rates the top modes would alias: drop them rather than fold them down.
        const bool fits = kTailModes[i].f < fMax;
        tailModes[i].design (Biquad::Type::bandPass, fs, std::min ((double) kTailModes[i].f, fMax), kTailModes[i].q);
        tailGain[i] = fits ? kTailModes[i].gain : 0.0f;
    }
    hill.design (Biquad::Type::bandPass, fs, kBridgeHillHz, kBridgeHillQ);
    hp1.design (Biquad::Type::highPass, fs, kRadiationHighPassHz, 0.5412); // 4th-order Butterworth
    hp2.design (Biquad::Type::highPass, fs, kRadiationHighPassHz, 1.3066);
    floorShelf.design (Biquad::Type::lowShelf, fs, 120.0, 0.7071, floorDb);
    // The neck radiates the contact force poorly at low frequencies (4th-order high-pass at 1.6 kHz).
    neckHp1.design (Biquad::Type::highPass, fs, 1600.0, 0.5412);
    neckHp2.design (Biquad::Type::highPass, fs, 1600.0, 1.3066);
    for (size_t i = 0; i < neckModes.size(); ++i)
        neckModes[i].design (Biquad::Type::bandPass, fs, std::min ((double) kNeckModes[i].f, fMax), kNeckModes[i].q);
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
    for (auto& m : lowModes)
        m.reset();
    for (auto& m : tailModes)
        m.reset();
    for (auto& m : neckModes)
        m.reset();
    for (auto* b : { &hill, &hp1, &hp2, &floorShelf, &neckHp1, &neckHp2 })
        b->reset();
}

BodyModel::Output BodyModel::process (float drive, float contact) noexcept
{
    float y = kBridgeHillGain * hill.process (drive);
    for (size_t i = 0; i < lowModes.size(); ++i)
        y += kLowModes[i].gain * lowModes[i].process (drive);
    for (size_t i = 0; i < tailModes.size(); ++i)
        y += tailGain[i] * tailModes[i].process (drive);
    y = floorShelf.process (hp2.process (hp1.process (y)));

    const float c = neckHp2.process (neckHp1.process (contact));
    float neck = 0.0f;
    for (size_t i = 0; i < neckModes.size(); ++i)
        neck += kNeckModes[i].gain * neckModes[i].process (c);
    return { y, kNeckGain * neckLevel * neck };
}

void BodyModel::primeDelta (float delta) noexcept
{
    // Band-pass filters have no DC gain, but priming keeps their state consistent.
    float sum = kBridgeHillGain * hill.primeDelta (delta);
    for (size_t i = 0; i < lowModes.size(); ++i)
        sum += kLowModes[i].gain * lowModes[i].primeDelta (delta);
    for (size_t i = 0; i < tailModes.size(); ++i)
        sum += tailGain[i] * tailModes[i].primeDelta (delta);
    floorShelf.primeDelta (hp2.primeDelta (hp1.primeDelta (sum)));
}
} // namespace ssn

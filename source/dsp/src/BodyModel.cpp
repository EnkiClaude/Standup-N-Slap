// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BodyModel.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
void BodyModel::prepare (double fs) noexcept
{
    sampleRate = fs;
    neckCoef = 1.0f - std::exp (-1.0f / (0.01f * (float) fs));
    const double fMax = 0.45 * fs;
    designModes();
    Biquad q;
    hp1.design (Biquad::Type::highPass, fs, kRadiationHighPassHz, 0.5412); // 4th-order Butterworth
    hp2.design (Biquad::Type::highPass, fs, kRadiationHighPassHz, 1.3066);
    floorShelf.design (Biquad::Type::lowShelf, fs, 120.0, 0.7071, floorDb);
    // The neck radiates the contact force poorly at low frequencies (4th-order high-pass at 1.6 kHz).
    neckHp1.design (Biquad::Type::highPass, fs, 1600.0, 0.5412);
    neckHp2.design (Biquad::Type::highPass, fs, 1600.0, 1.3066);
    for (size_t i = 0; i < kNeckModes.size(); ++i)
    {
        // As the tail modes: a mode that does not fit below fMax is dropped, not folded down.
        const bool fits = kNeckModes[i].f < fMax;
        q.design (Biquad::Type::bandPass, fs, std::min ((double) kNeckModes[i].f, fMax), kNeckModes[i].q);
        neckModes.set ((int) i, q, fits ? kNeckModes[i].gain : 0.0f);
    }
    reset();
}

void BodyModel::designModes() noexcept
{
    const double fs = sampleRate, fMax = 0.45 * fs;
    const double b = construction;
    const double plateQ = 1.0 - 0.35 * b, corpusQ = 1.0 - 0.2 * b;
    const double plateF = 1.0 + 0.06 * b, corpusF = 1.0 + 0.04 * b;
    Biquad q;
    q.design (Biquad::Type::bandPass, fs, kBridgeHillHz * plateF, kBridgeHillQ);
    modes.set (0, q, kBridgeHillGain * (float) (1.0 - 0.25 * b));
    for (size_t i = 0; i < kLowModes.size(); ++i)
    {
        const bool air = i == 0; // A0: the cavity, not the plates
        const double f = kLowModes[i].f * (air ? 1.0 : corpusF), qs = air ? 1.0 : corpusQ;
        q.design (Biquad::Type::bandPass, fs, f, kLowModes[i].q * qs);
        modes.set (1 + (int) i, q, kLowModes[i].gain); // stiff laminated back/ribs keep the corpus modes' strength
    }
    for (size_t i = 0; i < kTailModes.size(); ++i)
    {
        const double f = kTailModes[i].f * plateF;
        // At low sample rates the top modes would alias: drop them rather than fold them down.
        const bool fits = f < fMax;
        const double extra = f > 2000.0 ? 1.0 - 0.206 * b : 1.0; // −2 dB at b = 1
        q.design (Biquad::Type::bandPass, fs, std::min (f, fMax), kTailModes[i].q * plateQ);
        modes.set (1 + kNumLowModes + (int) i, q, fits ? kTailModes[i].gain * (float) (plateQ * extra) : 0.0f);
    }
}

void BodyModel::setConstruction (float c) noexcept
{
    c = std::clamp (c, 0.0f, 1.0f);
    if (std::abs (c - construction) < 1.0e-4f)
        return;
    construction = c;
    designModes(); // coefficients only: the state carries over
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
    neckCur = neckLevel;
    for (auto* b : { &hp1, &hp2, &floorShelf, &neckHp1, &neckHp2 })
        b->reset();
}

BodyModel::Output BodyModel::process (float drive, float contact) noexcept
{
    float y = modes.process (drive);
    y = floorShelf.process (hp2.process (hp1.process (y)));

    const float c = neckHp2.process (neckHp1.process (contact));
    const float neck = neckModes.process (c);
    neckCur += neckCoef * (neckLevel - neckCur); // glides (automation without zipper noise)
    return { y, kNeckGain * neckCur * neck };
}

void BodyModel::primeDelta (float delta) noexcept
{
    // Band-pass filters have no DC gain, but priming keeps their state consistent.
    const float sum = modes.primeDelta (delta);
    floorShelf.primeDelta (hp2.primeDelta (hp1.primeDelta (sum)));
}
} // namespace ssn

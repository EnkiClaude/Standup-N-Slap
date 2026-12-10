// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BodyFilter.h"

#include <algorithm>

namespace ssn
{
void BodyFilter::prepare (double fs) noexcept
{
    for (size_t i = 0; i < modes.size(); ++i)
        modes[i].design (Biquad::Type::bandPass, fs, kModes[i].f, kModes[i].q);
    hump.design (Biquad::Type::bandPass, fs, 520.0, 0.87);
    direct.design (Biquad::Type::lowPass, fs, 2500.0, 0.7071);
    hp1.design (Biquad::Type::highPass, fs, 58.0, 0.5412); // 4th-order Butterworth
    hp2.design (Biquad::Type::highPass, fs, 58.0, 1.3066);
    // The neck radiates the contact force poorly at low frequencies (4th-order high-pass at 1.6 kHz).
    neckHp1.design (Biquad::Type::highPass, fs, 1600.0, 0.5412);
    neckHp2.design (Biquad::Type::highPass, fs, 1600.0, 1.3066);
    for (size_t i = 0; i < neckModes.size(); ++i)
        neckModes[i].design (Biquad::Type::bandPass, fs, std::min ((double) kNeckModes[i].f, 0.45 * fs), kNeckModes[i].q);
    reset();
}

void BodyFilter::reset() noexcept
{
    for (auto& m : modes)
        m.reset();
    for (auto& m : neckModes)
        m.reset();
    for (auto* b : { &hump, &direct, &hp1, &hp2, &neckHp1, &neckHp2 })
        b->reset();
}

BodyFilter::Output BodyFilter::process (float drive, float contact) noexcept
{
    float body = 0.0f;
    for (size_t i = 0; i < modes.size(); ++i)
        body += kModes[i].gain * modes[i].process (drive);
    float y = body + 0.5f * hump.process (drive) + 0.25f * direct.process (drive);
    y = hp2.process (hp1.process (y));
    const float c = neckHp2.process (neckHp1.process (contact));
    float neck = 0.0f;
    for (size_t i = 0; i < neckModes.size(); ++i)
        neck += kNeckModes[i].gain * neckModes[i].process (c);
    return { y, kNeckGain * neckLevel * neck };
}

void BodyFilter::primeDelta (float delta) noexcept
{
    float sum = 0.0f;
    for (size_t i = 0; i < modes.size(); ++i)
        sum += kModes[i].gain * modes[i].primeDelta (delta);
    sum += 0.5f * hump.primeDelta (delta) + 0.25f * direct.primeDelta (delta);
    hp2.primeDelta (hp1.primeDelta (sum));
}
} // namespace ssn

// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BassEngine.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
void BassEngine::prepare (double sampleRate)
{
    for (size_t s = 0; s < strings.size(); ++s)
    {
        // Allow a few semitones of headroom below the open string (scordatura / extension).
        const auto lowest = (float) midiToHz (kOpenStringMidi[s] - 5, 440.0);
        strings[s].prepare (sampleRate, lowest * 0.95f);
    }
    reset();
    setParams (params);
}

void BassEngine::reset() noexcept
{
    for (auto& s : strings)
        s.reset();
    heldNote.fill (-1);
}

void BassEngine::setParams (const EngineParams& p) noexcept
{
    params = p;
    for (auto& s : strings)
        s.setParams (params.string);
}

void BassEngine::noteOn (int midiNote, float velocity) noexcept
{
    const int s = StringAllocator::stringForNote (midiNote);
    if (s < 0)
        return;

    velocity = std::clamp (velocity, 0.0f, 1.0f);
    // Harder plucks: louder, and a narrower effective contact (brighter attack).
    const float amplitude = 0.1f + 0.9f * std::pow (velocity, 1.5f);
    const float widthScale = 1.4f - 0.8f * velocity;

    strings[(size_t) s].pluck ((float) midiToHz (midiNote, params.a4Hz), amplitude, widthScale);
    heldNote[(size_t) s] = midiNote;
}

void BassEngine::noteOff (int midiNote) noexcept
{
    for (size_t s = 0; s < strings.size(); ++s)
    {
        if (heldNote[s] == midiNote)
        {
            strings[s].release();
            heldNote[s] = -1;
        }
    }
}

void BassEngine::allNotesOff() noexcept
{
    for (size_t s = 0; s < strings.size(); ++s)
    {
        strings[s].release();
        heldNote[s] = -1;
    }
}

void BassEngine::render (float* out, int numSamples) noexcept
{
    const float g = params.outputGain * 0.5f;
    for (int i = 0; i < numSamples; ++i)
    {
        float sum = 0.0f;
        for (auto& s : strings)
            sum += s.processSample();
        out[i] = sum * g;
    }
}
} // namespace ssn

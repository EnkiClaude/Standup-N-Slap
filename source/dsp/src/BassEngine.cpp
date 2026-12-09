// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BassEngine.h"
#include "ssn/Denormals.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
void BassEngine::prepare (double fs)
{
    sampleRate = fs;
    for (size_t s = 0; s < eco.size(); ++s)
    {
        // Allow a few semitones of headroom below the open string (scordatura / extension).
        const auto lowest = (float) midiToHz (kOpenStringMidi[s] - 5, 440.0);
        eco[s].prepare (fs, lowest * 0.95f);
    }
    for (int s = 0; s < kNumStrings; ++s)
    {
        hybrid[(size_t) s].setStop (makeSetup (s, kOpenStringMidi[(size_t) s]), 0.0f);
        hybrid[(size_t) s].prepare (fs);
    }
    body.prepare (fs);
    reset();
    setParams (params);
}

void BassEngine::reset() noexcept
{
    for (auto& s : eco)
        s.reset();
    for (auto& s : hybrid)
        s.reset();
    body.reset();
    heldNote.fill (-1);
}

void BassEngine::setParams (const EngineParams& p) noexcept
{
    const bool modeChanged = p.mode != params.mode;
    const bool stringChanged = p.material != params.material || p.actionScale != params.actionScale
                               || p.fingerDamping != params.fingerDamping || p.a4Hz != params.a4Hz;
    params = p;
    for (auto& s : eco)
        s.setParams (params.string);
    body.setNeckLevel (params.neckLevel);

    if (modeChanged)
        reset();
    else if (stringChanged)
    {
        // Re-stop each string at its current note with the new material / setup.
        for (int s = 0; s < kNumStrings; ++s)
        {
            auto setup = makeSetup (s, kOpenStringMidi[(size_t) s]);
            setup.semitones = hybrid[(size_t) s].currentSemitones();
            hybrid[(size_t) s].setStop (setup, 0.0f);
        }
    }
}

StringSetup BassEngine::makeSetup (int stringIndex, int midiNote) const noexcept
{
    StringSetup s;
    s.stringIndex = stringIndex;
    s.semitones = (float) (midiNote - kOpenStringMidi[(size_t) stringIndex]);
    s.material = &getMaterial (params.material);
    s.actionScale = params.actionScale;
    s.a4Hz = params.a4Hz;
    s.fingerDamping = params.fingerDamping;
    return s;
}

bool BassEngine::isStringActive (int s) const noexcept
{
    return params.mode == EngineMode::eco ? eco[(size_t) s].isActive() : hybrid[(size_t) s].isActive();
}

void BassEngine::noteOn (int midiNote, float velocity) noexcept
{
    const int s = StringAllocator::stringForNote (midiNote);
    if (s < 0)
        return;
    velocity = std::clamp (velocity, 0.0f, 1.0f);

    if (params.mode == EngineMode::eco)
    {
        // Harder plucks: louder, and a narrower effective contact (brighter attack).
        const float amplitude = 0.1f + 0.9f * std::pow (velocity, 1.5f);
        const float widthScale = 1.4f - 0.8f * velocity;
        eco[(size_t) s].pluck ((float) midiToHz (midiNote, params.a4Hz), amplitude, widthScale);
        heldNote[(size_t) s] = midiNote;
        return;
    }

    auto& str = hybrid[(size_t) s];
    const bool legato = heldNote[(size_t) s] >= 0 && params.glideTime > 0.0f && str.isActive();
    str.setMute (0.0f);
    str.setStop (makeSetup (s, midiNote), legato ? params.glideTime : 0.0f);
    heldNote[(size_t) s] = midiNote;
    if (legato)
        return; // slide: the left hand moves, the right hand does not pluck again

    PluckParams p;
    p.position = params.pluckPosition;
    p.width = params.fingerWidth * (1.3f - 0.5f * velocity); // harder = more fingertip, less pad
    p.releaseTime = params.releaseTime * (1.5f - velocity);
    p.verticalFraction = params.pluckAngle;
    p.amplitude = 0.0015f + 0.0065f * std::pow (velocity, 1.3f); // ≈ 2–8 mm
    p.retain = 0.2f;

    // The pulled string pushes on the bridge before it is let go: pre-charge the body.
    const float before = str.staticBridgeDrive();
    str.pluck (p, 1.0f);
    body.primeDelta (str.staticBridgeDrive() - before);
}

void BassEngine::noteOff (int midiNote) noexcept
{
    for (size_t s = 0; s < heldNote.size(); ++s)
    {
        if (heldNote[s] != midiNote)
            continue;
        heldNote[s] = -1;
        if (params.mode == EngineMode::eco)
            eco[s].release();
        else
            hybrid[s].setMute (6.9078f / std::max (params.releaseMuteT60, 0.01f));
    }
}

void BassEngine::allNotesOff() noexcept
{
    for (size_t s = 0; s < heldNote.size(); ++s)
    {
        eco[s].release();
        hybrid[s].setMute (6.9078f / 0.05f);
        heldNote[s] = -1;
    }
}

void BassEngine::render (float* out, int numSamples) noexcept
{
    ScopedFlushDenormals ftz;
    const float g = params.outputGain;
    if (params.mode == EngineMode::eco)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float sum = 0.0f;
            for (auto& s : eco)
                sum += s.processSample();
            out[i] = sum * g * 0.5f;
        }
        return;
    }

    const float gs = g * kStandardGain;
    for (int i = 0; i < numSamples; ++i)
    {
        float drive = 0.0f, contact = 0.0f;
        for (auto& s : hybrid)
        {
            if (! s.isActive())
                continue;
            s.tick();
            drive += s.bridgeDrive();
            contact += s.contactForce();
        }
        out[i] = body.process (drive, contact) * gs;
    }
}
} // namespace ssn

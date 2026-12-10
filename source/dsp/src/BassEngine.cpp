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
    sympathetic.prepare (fs);
    pickups.prepare (fs);
    preamp.prepare (fs);
    clack.prepare (fs);
    reset();
    setParams (params);
}

void BassEngine::reset() noexcept
{
    for (auto& s : eco)
        s.reset();
    for (auto& s : hybrid)
    {
        s.reset();
        s.setExternalForce (0.3f, 0.08f, 0.0f);
        s.setMute (0.0f);
    }
    for (auto& p : pulses)
        p = {};
    muteSigma.fill (0.0f);
    handMuted.fill (false);
    body.reset();
    sympathetic.reset();
    pickups.reset();
    preamp.reset();
    clack.reset();
    heldNote.fill (-1);
}

void BassEngine::setParams (const EngineParams& p) noexcept
{
    const bool modeChanged = p.mode != params.mode;
    const bool stringChanged = p.material != params.material || p.actionScale != params.actionScale
                               || p.fingerDamping != params.fingerDamping || p.a4Hz != params.a4Hz
                               || p.clickBrightness != params.clickBrightness;
    if (p.articulation != params.articulation)
        articulation = p.articulation; // the latest of parameter change / keyswitch wins
    params = p;
    for (auto& s : eco)
        s.setParams (params.string);
    body.setNeckLevel (params.neckLevel);
    body.setFloorDb (params.floorDb);
    sympathetic.setLevel (params.sympathetic);
    auto levels = params.pickups;
    levels.magnetic *= kMagneticSensitivity[(size_t) params.material];
    pickups.setLevels (levels);
    preamp.setSettings (params.preamp);
    if (stringChanged || modeChanged || ! sympatheticConfigured)
    {
        for (int s = 0; s < kNumStrings; ++s)
            sympathetic.configure (s, getMaterial (params.material), params.a4Hz);
        sympatheticConfigured = true;
    }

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
    s.contactStiffnessScale = params.clickBrightness;
    return s;
}

bool BassEngine::isStringActive (int s) const noexcept
{
    return params.mode == EngineMode::eco ? eco[(size_t) s].isActive() : hybrid[(size_t) s].isActive();
}

void BassEngine::raiseMute (size_t s, float sigma) noexcept
{
    // Mutes only ever get firmer until the next pluck lifts them.
    if (sigma > muteSigma[s])
    {
        muteSigma[s] = sigma;
        hybrid[s].setMute (sigma);
    }
}

void BassEngine::noteOn (int midiNote, float velocity) noexcept
{
    velocity = std::clamp (velocity, 0.0f, 1.0f);
    if (midiNote >= midimap::kKeyswitchFirst && midiNote <= midimap::kKeyswitchLast)
    {
        articulation = (Articulation) (midiNote - midimap::kKeyswitchFirst);
        return;
    }
    if (midiNote >= midimap::kHandSlapFirst && midiNote <= midimap::kHandSlapLast)
    {
        handSlap (midimap::handPartForNote (midiNote), velocity);
        return;
    }

    const int s = StringAllocator::stringForNote (midiNote);
    if (s < 0)
        return;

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
    const bool legato = heldNote[(size_t) s] >= 0 && params.glideTime > 0.0f && str.isActive()
                        && muteSigma[(size_t) s] == 0.0f;
    str.setStop (makeSetup (s, midiNote), legato ? params.glideTime : 0.0f);
    heldNote[(size_t) s] = midiNote;
    if (legato)
        return; // slide: the left hand moves, the right hand does not pluck again

    Articulation art = articulation;
    if ((art == Articulation::pizz || art == Articulation::thumb) && velocity < params.ghostThreshold)
        art = Articulation::ghost;
    const auto e = makeExcitation (art, std::max (velocity, 0.05f), params.exciter);

    muteSigma[(size_t) s] = 0.0f;
    handMuted[(size_t) s] = false;
    str.setMute (0.0f);
    // The pulled string pushes on the bridge before it is let go: pre-charge the body.
    const float before = str.staticBridgeDrive();
    str.pluck (e.pluck, 1.0f);
    const float step = str.staticBridgeDrive() - before;
    body.primeDelta (step);
    pickups.primeDelta (step);
    if (e.muteSigma > 0.0f)
        raiseMute ((size_t) s, e.muteSigma);
}

void BassEngine::handSlap (HandPart part, float velocity) noexcept
{
    if (params.mode != EngineMode::standard)
        return;
    velocity = std::clamp (velocity, 0.0f, 1.0f);
    const auto spec = handSlapSpec (part);
    for (auto& p : pulses)
    {
        p.active = true;
        p.pos = 0;
        p.length = std::max (1, (int) (spec.duration * sampleRate));
        p.peak = spec.forceMin + (spec.forceMax - spec.forceMin) * velocity;
        p.position = spec.position;
        p.width = spec.width;
        p.muteAt = params.handSlapMute > 0.0f ? (int) (spec.muteDelay * sampleRate) : -1;
        p.muteSigma = params.handSlapMute * 6.9078f / spec.muteT60;
    }
    clack.trigger (spec, 0.3f + 0.7f * velocity);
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
            raiseMute (s, 6.9078f / std::max (params.releaseMuteT60, 0.01f));
    }
}

void BassEngine::allNotesOff() noexcept
{
    for (size_t s = 0; s < heldNote.size(); ++s)
    {
        eco[s].release();
        raiseMute (s, 6.9078f / 0.05f);
        handMuted[s] = true;
        heldNote[s] = -1;
    }
}

void BassEngine::render (float* out, int numSamples, float* fingerboardPickup) noexcept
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
            out[i] = Preamp::ceiling (preamp.process (sum * 0.5f) * g);
            if (fingerboardPickup != nullptr)
                fingerboardPickup[i] = 0.0f;
        }
        return;
    }

    pickups.setAlwaysFingerboard (fingerboardPickup != nullptr);
    const float gc = kClackGain * params.handSlapLevel;
    constexpr float pi = 3.14159265358979f;
    for (int i = 0; i < numSamples; ++i)
    {
        float drive = 0.0f, contact = 0.0f, velocity = 0.0f;
        for (size_t s = 0; s < hybrid.size(); ++s)
        {
            auto& str = hybrid[s];
            auto& p = pulses[s];
            if (p.active)
            {
                // Half-sine palm push towards the board, then the hand stays and mutes.
                const float f = p.pos < p.length ? p.peak * std::sin (pi * (float) p.pos / (float) p.length) : 0.0f;
                str.setExternalForce (p.position, p.width, -f);
                if (p.pos == p.muteAt)
                {
                    raiseMute (s, p.muteSigma);
                    handMuted[s] = true;
                }
                ++p.pos;
                if (p.pos > p.length && p.pos > p.muteAt)
                    p.active = false;
            }
            // Silent strings resonate sympathetically; a sounding one is the physical model's job.
            const bool active = str.isActive();
            sympathetic.setEnabled ((int) s, ! active && ! handMuted[s]);
            if (! active)
                continue;
            str.tick();
            drive += str.bridgeDrive();
            contact += str.contactForce();
            velocity += str.pickupVelocity();
        }
        drive += sympathetic.process (drive);
        const auto y = body.process (drive, contact);
        const float click = kClickCeiling * std::tanh (y.neck * kNeckScale / kClickCeiling);
        const float bodyOut = y.body * kStandardGain;
        const float slap = clack.process() * gc;

        PickupInputs in;
        in.mic = bodyOut + click + slap;
        in.bodyLow = bodyOut;
        in.bridgeForce = drive;
        in.contact = contact;
        in.stringVelocity = velocity;
        in.clack = slap;
        const auto stems = pickups.processStems (in);
        const auto& lv = pickups.levels();
        const float mix = lv.mic * stems.mic + lv.piezo * stems.piezo + lv.magnetic * stems.magnetic
                          + lv.fingerboard * stems.fingerboard;
        out[i] = Preamp::ceiling (preamp.process (mix) * g);
        if (fingerboardPickup != nullptr)
            fingerboardPickup[i] = stems.fingerboard;
    }
}
} // namespace ssn

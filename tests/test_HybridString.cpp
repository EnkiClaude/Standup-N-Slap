// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "ssn/BassEngine.h"
#include "ssn/Denormals.h"
#include "ssn/HybridString.h"

#include <cmath>
#include <random>
#include <vector>

using namespace ssn;

namespace
{
double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b; ++i)
        s += (double) x[i] * x[i];
    return std::sqrt (s / (double) (b - a));
}
} // namespace

TEST_CASE ("Hybrid string: grid-to-modal hand-off is inaudible", "[hybrid][lod]")
{
    ScopedFlushDenormals ftz;
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const int string = GENERATE (0, 1, 2, 3);
    StringSetup setup;
    setup.stringIndex = string;
    setup.semitones = 5.0f;
    setup.material = &getMaterial (MaterialId::synthetic);

    std::vector<float> out[2];
    int handoff = -1;
    for (int lod = 0; lod < 2; ++lod)
    {
        HybridString h;
        h.setStop (setup, 0.0f);
        h.prepare (fs);
        h.setLevelOfDetail (lod == 1);
        PluckParams p;
        p.verticalFraction = 0.5f;
        h.pluck (p, 1.0f);
        for (int i = 0; i < (int) (0.6 * fs); ++i)
        {
            h.tick();
            out[lod].push_back (h.bridgeDrive());
            if (lod == 1 && handoff < 0 && ! h.isVerticalOnGrid())
                handoff = i;
        }
    }
    REQUIRE (handoff > 0);
    const auto a = (size_t) handoff - (size_t) (0.012 * fs), b = (size_t) handoff + (size_t) (0.05 * fs);
    std::vector<float> diff (out[0].size());
    for (size_t i = 0; i < diff.size(); ++i)
        diff[i] = out[0][i] - out[1][i];
    const double errDb = 20.0 * std::log10 (rms (diff, a, b) / rms (out[0], a, b));
    INFO ("fs=" << fs << " string=" << string << " handoff at " << handoff / fs << " s, error " << errDb << " dB");
    CHECK (errDb < -45.0);
}

TEST_CASE ("Hybrid string: modal-to-grid hand-off carries on without a jump", "[hybrid][lod]")
{
    // A ringing modal string goes back to the grid (a palm force or a re-pluck does this):
    // the output must carry on as if it had stayed on the grid.
    ScopedFlushDenormals ftz;
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const int string = GENERATE (0, 1, 2, 3);
    StringSetup setup;
    setup.stringIndex = string;
    setup.semitones = 5.0f;
    setup.material = &getMaterial (MaterialId::synthetic);

    std::vector<float> out[2];
    int back = -1;
    for (int lod = 0; lod < 2; ++lod)
    {
        HybridString h;
        h.setStop (setup, 0.0f);
        h.prepare (fs);
        h.setLevelOfDetail (lod == 1);
        PluckParams p;
        p.verticalFraction = 0.5f;
        h.pluck (p, 1.0f);
        int handoff = -1;
        for (int i = 0; i < (int) (0.8 * fs); ++i)
        {
            if (lod == 1 && handoff < 0 && ! h.isVerticalOnGrid())
                handoff = i;
            if (lod == 1 && handoff > 0 && back < 0 && i == handoff + (int) (0.1 * fs))
            {
                back = i;
                h.setExternalForce (0.3f, 0.08f, 1.0e-9f); // wakes the grid; the force is negligible
                REQUIRE (h.isVerticalOnGrid());
            }
            h.tick();
            out[lod].push_back (h.bridgeDrive());
        }
    }
    REQUIRE (back > 0);
    const auto a = (size_t) back, b = (size_t) back + (size_t) (0.02 * fs);
    std::vector<float> diff (out[0].size());
    for (size_t i = 0; i < diff.size(); ++i)
        diff[i] = out[0][i] - out[1][i];
    const double errDb = 20.0 * std::log10 (rms (diff, a, b) / rms (out[0], a, b));
    // The first samples after the switch, where a stale decimator history shows (peak error
    // against the signal's level).
    double peak = 0.0;
    for (size_t i = a; i < a + 32; ++i)
        peak = std::max (peak, (double) std::abs (diff[i]));
    const double peakDb = 20.0 * std::log10 (peak / rms (out[0], a, b));
    INFO ("fs=" << fs << " string=" << string << " back to the grid at " << back / fs << " s, error " << errDb
                << " dB, first samples " << peakDb << " dB");
    CHECK (errDb < -40.0);
    CHECK (peakDb < -40.0);
}

TEST_CASE ("Hybrid string: vibrato does not shorten the decay", "[hybrid][expression]")
{
    // Phase 6 regression: the cheap retune once fell back to resampling the grid on every
    // upward bend (the grid sits at its stability limit), losing ~15 dB in a second.
    ScopedFlushDenormals ftz;
    const double fs = GENERATE (44100.0, 96000.0);
    const int string = GENERATE (0, 2, 3);
    const float semis = GENERATE (0.0f, 7.0f);
    const bool lod = GENERATE (false, true);
    StringSetup setup;
    setup.stringIndex = string;
    setup.semitones = semis;
    setup.material = &getMaterial (MaterialId::steel);

    double energy[2][2] {}; // [vibrato][first / last 0.2 s]
    for (int vib = 0; vib < 2; ++vib)
    {
        HybridString h;
        h.setStop (setup, 0.0f);
        h.prepare (fs);
        h.setLevelOfDetail (lod);
        PluckParams p;
        p.verticalFraction = 0.5f;
        h.pluck (p, 1.0f);
        const int n = (int) fs;
        for (int i = 0; i < n; ++i)
        {
            if (vib == 1)
                h.setPitchOffset (0.3f * (float) std::sin (2.0 * 3.141592653589793 * 5.5 * i / fs));
            h.tick();
            const double b = h.bridgeDrive();
            if (i < n / 5)
                energy[vib][0] += b * b;
            else if (i >= n - n / 5)
                energy[vib][1] += b * b;
        }
    }
    const double decayPlain = 10.0 * std::log10 (energy[0][0] / energy[0][1]);
    const double decayVib = 10.0 * std::log10 (energy[1][0] / energy[1][1]);
    INFO ("fs=" << fs << " string=" << string << " semis=" << semis << " lod=" << lod
                << ": decay " << decayPlain << " dB plain, " << decayVib << " dB with vibrato");
    CHECK (std::abs (decayVib - decayPlain) < 1.5);
}

TEST_CASE ("Hybrid string: re-plucks, slides and palm forces across hand-offs stay finite", "[hybrid][fuzz]")
{
    ScopedFlushDenormals ftz;
    std::mt19937 rng (77);
    std::uniform_real_distribution<float> u01 (0.0f, 1.0f);
    for (int run = 0; run < 24; ++run)
    {
        const double fs = run % 2 ? 48000.0 : 96000.0;
        HybridString h;
        StringSetup setup;
        setup.stringIndex = run % 4;
        setup.material = &getMaterial ((MaterialId) (run % 3));
        h.setStop (setup, 0.0f);
        h.prepare (fs);
        float peak = 0.0f;
        for (int ev = 0; ev < 6; ++ev)
        {
            auto s = setup;
            s.semitones = std::floor (u01 (rng) * 14.0f);
            h.setStop (s, u01 (rng) < 0.5f ? 0.05f : 0.0f);
            PluckParams p;
            p.verticalFraction = u01 (rng);
            p.amplitude = 0.002f + 0.008f * u01 (rng);
            if (u01 (rng) < 0.8f)
                h.pluck (p, 1.0f);
            else
                h.setExternalForce (0.3f, 0.08f, -20.0f);
            for (int i = 0; i < (int) (0.35 * fs); ++i)
            {
                if (i == (int) (0.007 * fs))
                    h.setExternalForce (0.3f, 0.08f, 0.0f);
                h.tick();
                REQUIRE (std::isfinite (h.bridgeDrive()));
                peak = std::max (peak, std::abs (h.bridgeDrive()));
            }
        }
        CHECK (peak < 2000.0f);
    }
}

TEST_CASE ("Engine: Standard mode is in tune, sleeps, and legato slides without re-plucking", "[engine][hybrid]")
{
    BassEngine e;
    e.prepare (48000.0);
    std::vector<float> buf (48000);

    e.noteOn (33, 0.8f); // A1 open
    e.render (buf.data(), 4800);
    CHECK (e.heldNoteOnString (1) == 33);
    e.noteOn (35, 0.8f); // B1 on the A string while A1 is held → slide
    CHECK (e.heldNoteOnString (1) == 35);
    e.render (buf.data(), 9600);
    CHECK (std::abs (e.hybridString (1).currentSemitones() - 2.0f) < 1e-4f);
    e.noteOff (33);
    e.noteOff (35);
    for (int i = 0; i < 4; ++i)
        e.render (buf.data(), (int) buf.size());
    for (int s = 0; s < kNumStrings; ++s)
        CHECK_FALSE (e.isStringActive (s));
    for (float v : buf)
        REQUIRE (std::isfinite (v));
}

TEST_CASE ("Hybrid string: a bend made while modal, then a re-pluck, keeps the grid in tune", "[hybrid][lod][expression]")
{
    // Bend while the vertical polarisation is modal, re-pluck (back onto the grid), bend a
    // little more: the grid must follow the same base as the modal models (not double the bend).
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    StringSetup setup;
    setup.stringIndex = 2;
    setup.semitones = 3.0f;
    setup.material = &getMaterial (MaterialId::steel);
    std::vector<float> out[2];
    for (int lod = 0; lod < 2; ++lod)
    {
        HybridString h;
        h.setStop (setup, 0.0f);
        h.prepare (fs);
        h.setLevelOfDetail (lod == 1);
        PluckParams p;
        p.verticalFraction = 0.5f;
        h.pluck (p, 1.0f);
        for (int i = 0; i < (int) (0.6 * fs); ++i)
            h.tick();
        if (lod == 1)
            REQUIRE_FALSE (h.isVerticalOnGrid());
        h.setPitchOffset (0.4f);
        for (int i = 0; i < (int) (0.05 * fs); ++i)
            h.tick();
        h.pluck (p, 1.0f);
        h.setPitchOffset (0.41f);
        for (int i = 0; i < (int) (0.15 * fs); ++i)
        {
            h.tick();
            out[lod].push_back (h.bridgeDrive());
        }
    }
    std::vector<float> diff (out[0].size());
    for (size_t i = 0; i < diff.size(); ++i)
        diff[i] = out[0][i] - out[1][i];
    const double errDb = 20.0 * std::log10 (rms (diff, 0, diff.size()) / rms (out[0], 0, diff.size()));
    INFO ("error " << errDb << " dB");
    CHECK (errDb < -30.0);
}

TEST_CASE ("Hybrid string: a reset during a slide leaves the string at the slide's note", "[hybrid]")
{
    HybridString h;
    StringSetup setup;
    setup.stringIndex = 1;
    setup.material = &getMaterial (MaterialId::steel);
    h.setStop (setup, 0.0f);
    h.prepare (48000.0);
    PluckParams p;
    h.pluck (p, 1.0f);
    setup.semitones = 5.0f;
    h.setStop (setup, 0.5f);
    for (int i = 0; i < 12000; ++i)
        h.tick();
    REQUIRE (h.isSliding());
    h.reset();
    CHECK (h.currentSemitones() == 5.0f);
    CHECK_FALSE (h.isSliding());
}

// SPDX-License-Identifier: AGPL-3.0-only
// Phase 3 acceptance: fingerboard collision, slap / snap exciters, hand slap.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "ssn/BassEngine.h"
#include "ssn/Biquad.h"
#include "ssn/Denormals.h"

#include <array>
#include <cmath>
#include <vector>

using namespace ssn;

namespace
{
std::vector<float> renderNote (EngineParams p, double fs, int midi, float vel, Articulation art, double seconds = 0.6)
{
    BassEngine e;
    e.prepare (fs);
    p.articulation = art;
    e.setParams (p);
    e.noteOn (midi, vel);
    std::vector<float> out ((size_t) (seconds * fs));
    e.render (out.data(), (int) out.size());
    return out;
}

double peakOf (const std::vector<float>& x)
{
    double pk = 0.0;
    for (float v : x)
        pk = std::max (pk, (double) std::abs (v));
    return pk;
}

/** RMS of x band-passed (4th-order) around fc over [0, n). */
double bandRms (const std::vector<float>& x, double fs, double fc, double q, size_t n)
{
    Biquad a, b;
    a.design (Biquad::Type::bandPass, fs, fc, q);
    b.design (Biquad::Type::bandPass, fs, fc, q);
    double e = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const float y = b.process (a.process (x[i]));
        e += (double) y * y;
    }
    return std::sqrt (e / (double) n);
}

double clickDbReNotePeak (const std::vector<float>& withClick, const std::vector<float>& bridgeOnly, double fs)
{
    Biquad h1, h2;
    h1.design (Biquad::Type::highPass, fs, 2000.0, 0.5412);
    h2.design (Biquad::Type::highPass, fs, 2000.0, 1.3066);
    const size_t n = (size_t) (0.03 * fs);
    double e = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const float y = h2.process (h1.process (withClick[i]));
        e += (double) y * y;
    }
    return 20.0 * std::log10 (std::sqrt (e / (double) n) / peakOf (bridgeOnly));
}

struct Bursts { std::vector<double> startMs, energy; };

Bursts contactBursts (HybridString& h, double fs, double seconds)
{
    std::vector<float> c;
    float mx = 0.0f;
    for (int i = 0; i < (int) (seconds * fs); ++i)
    {
        h.tick();
        c.push_back (h.contactForce());
        mx = std::max (mx, std::abs (c.back()));
    }
    Bursts b;
    int last = -1 << 20;
    const int sep = (int) (0.001 * fs);
    for (int i = 0; i < (int) c.size(); ++i)
        if (std::abs (c[(size_t) i]) > 0.01f * mx)
        {
            if (i - last > sep)
            {
                b.startMs.push_back (1000.0 * i / fs);
                b.energy.push_back (0.0);
            }
            b.energy.back() += (double) c[(size_t) i] * c[(size_t) i];
            last = i;
        }
    return b;
}
} // namespace

TEST_CASE ("Slap click sits 6-15 dB below the note and is adjustable", "[slap][level]")
{
    ScopedFlushDenormals ftz;
    const int midi = GENERATE (28, 33, 38, 43);
    EngineParams p;
    auto q = p;
    q.neckLevel = 0.0f;
    const auto full = renderNote (p, 48000.0, midi, 0.8f, Articulation::slap);
    const auto bridge = renderNote (q, 48000.0, midi, 0.8f, Articulation::slap);
    const double db = clickDbReNotePeak (full, bridge, 48000.0);
    q.neckLevel = 0.25f;
    const double dbLow = clickDbReNotePeak (renderNote (q, 48000.0, midi, 0.8f, Articulation::slap), bridge, 48000.0);
    INFO ("midi " << midi << ": click " << db << " dB, at Click Level -12 dB: " << dbLow << " dB");
    CHECK (db > -15.0);
    CHECK (db < -6.0);
    // Click Level scales the neck radiation only. Since Phase 4 the fitted body also passes
    // part of the impact through the bridge (its high-frequency modes), which this control
    // does not touch, so −12 dB on the neck moves the total click by 3–5 dB.
    CHECK (dbLow < db - 3.0);
    CHECK (clickDbReNotePeak (bridge, bridge, 48000.0) < db - 6.0); // the neck path dominates
    CHECK (peakOf (full) < 1.0); // headroom at default output gain
}

TEST_CASE ("Slap click energy peaks between 2 and 10 kHz", "[slap][spectrum]")
{
    ScopedFlushDenormals ftz;
    const int midi = GENERATE (28, 38);
    EngineParams p, q;
    q.neckLevel = 0.0f;
    const auto full = renderNote (p, 48000.0, midi, 0.8f, Articulation::slap);
    const auto bridge = renderNote (q, 48000.0, midi, 0.8f, Articulation::slap);
    std::vector<float> click (full.size());
    for (size_t i = 0; i < click.size(); ++i)
        click[i] = full[i] - bridge[i];
    double best = 0.0, bestF = 0.0;
    for (double f = 250.0; f < 16000.0; f *= std::pow (2.0, 1.0 / 3.0))
    {
        const double e = bandRms (click, 48000.0, f, 4.3, (size_t) (0.05 * 48000.0));
        if (e > best)
        {
            best = e;
            bestF = f;
        }
    }
    INFO ("midi " << midi << ": click peaks at " << bestF << " Hz");
    CHECK (bestF >= 2000.0);
    CHECK (bestF <= 10000.0);
}

TEST_CASE ("Fingerboard impacts follow the string period", "[slap][pitch]")
{
    ScopedFlushDenormals ftz;
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const int string = GENERATE (0, 1, 2, 3);
    StringSetup s;
    s.stringIndex = string;
    HybridString h;
    h.setStop (s, 0.0f);
    h.prepare (fs);
    h.setLevelOfDetail (false);
    h.pluck (makeExcitation (Articulation::slap, 0.8f, {}).pluck, 1.0f);
    const auto b = contactBursts (h, fs, 0.2);
    REQUIRE (b.startMs.size() >= 2);
    const double ratio = (b.startMs[1] - b.startMs[0]) / (1000.0 / s.f0());
    INFO ("fs " << fs << " string " << string << ": second impact after " << ratio << " periods");
    CHECK (ratio > 0.5);
    CHECK (ratio < 0.75);
}

TEST_CASE ("Snaps rebound 2-5 times within 20 dB and die away in 15-50 ms", "[snap][rebounds]")
{
    ScopedFlushDenormals ftz;
    const int string = GENERATE (0, 1, 2);
    StringSetup s;
    s.stringIndex = string;
    HybridString h;
    h.setStop (s, 0.0f);
    h.prepare (48000.0);
    h.pluck (makeExcitation (Articulation::snap, 0.8f, {}).pluck, 1.0f);
    const auto b = contactBursts (h, 48000.0, 0.25);
    int within = 0;
    double lastStrong = 0.0;
    for (size_t i = 0; i < b.energy.size(); ++i)
        if (b.energy[i] > 0.01 * b.energy[0])
        {
            ++within;
            lastStrong = b.startMs[i];
        }
    INFO ("string " << string << ": " << within << " impacts within 20 dB, last at " << lastStrong << " ms");
    CHECK (within >= 2);
    CHECK (within <= 5);
    CHECK (lastStrong > 15.0);
    CHECK (lastStrong < 50.0);
}

TEST_CASE ("Extreme slaps stay finite: zero action, maximum pull, any stiffness", "[slap][stability]")
{
    ScopedFlushDenormals ftz;
    const double fs = GENERATE (44100.0, 96000.0);
    const float stiffness = GENERATE (0.25f, 1.0f, 4.0f);
    const int material = GENERATE (0, 1, 2);
    EngineParams p;
    p.actionScale = 0.0f;
    p.exciter.pullHeight = 1.6f;
    p.clickBrightness = stiffness;
    p.material = (MaterialId) material;
    BassEngine e;
    e.prepare (fs);
    e.setParams (p);
    std::vector<float> out ((size_t) (0.25 * fs));
    double peak = 0.0;
    for (int midi : { 28, 40, 45, 55 })
        for (int art : { (int) Articulation::slap, (int) Articulation::snap })
        {
            e.noteOn (12 + art, 1.0f);
            e.noteOn (midi, 1.0f);
            e.noteOn (84, 1.0f);
            e.render (out.data(), (int) out.size());
            for (float v : out)
            {
                REQUIRE (std::isfinite (v));
                peak = std::max (peak, (double) std::abs (v));
            }
        }
    float pen = 0.0f;
    for (int s = 0; s < kNumStrings; ++s)
        pen = std::max (pen, e.hybridString (s).vertical().getMaxPenetration());
    INFO ("fs " << fs << " stiffness x" << stiffness << " material " << material << ": peak " << peak
                << ", max penetration " << pen * 1000.0f << " mm");
    CHECK (peak < 4.0);
    CHECK (pen < 0.002f);
}

TEST_CASE ("Hand slap drives every string into the board and mutes the held note", "[handslap]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    BassEngine e;
    e.prepare (fs);
    e.noteOn (33, 0.9f); // A1, pizz
    std::vector<float> buf (1);
    // String-level measure (the body keeps ringing from the slap's own thump).
    auto stringRms = [&] (int samples, std::array<bool, kNumStrings>* touched) {
        double s = 0.0;
        for (int i = 0; i < samples; ++i)
        {
            e.render (buf.data(), 1);
            const double d = e.hybridString (1).bridgeDrive();
            s += d * d;
            if (touched != nullptr)
                for (int k = 0; k < kNumStrings; ++k)
                    (*touched)[(size_t) k] = (*touched)[(size_t) k] || e.hybridString (k).contactForce() != 0.0f;
        }
        return std::sqrt (s / samples);
    };
    stringRms ((int) (0.2 * fs), nullptr);
    const double before = stringRms ((int) (0.1 * fs), nullptr);

    e.noteOn (84, 0.8f); // palm
    std::array<bool, kNumStrings> touched {};
    stringRms ((int) (0.2 * fs), &touched);
    const double after = stringRms ((int) (0.1 * fs), nullptr);
    for (int k = 0; k < kFourStrings; ++k) // the four fitted strings (no low B by default)
        CHECK (touched[(size_t) k]);
    CHECK_FALSE (touched[(size_t) kLowBString]);
    INFO ("A string before " << 20 * std::log10 (before) << " dB, 0.2-0.3 s after the slap " << 20 * std::log10 (after) << " dB");
    CHECK (after < before * 0.03); // ≥ 30 dB quieter
    CHECK (e.heldNoteOnString (1) == 33); // still held: the next pluck lifts the mute
}

TEST_CASE ("Keyswitches select the technique; soft notes become ghost notes", "[engine][articulation]")
{
    BassEngine e;
    e.prepare (48000.0);
    EngineParams quiet;
    quiet.sympathetic = 0.0f; // measure the ghost string alone (the open strings would ring along)
    e.setParams (quiet);
    CHECK (e.currentArticulation() == Articulation::pizz);
    e.noteOn (midimap::kKeyswitchFirst + 2, 1.0f);
    CHECK (e.currentArticulation() == Articulation::slap);
    CHECK (e.heldNoteOnString (0) == -1); // a keyswitch is not a note
    e.noteOn (midimap::kKeyswitchFirst, 1.0f);
    CHECK (e.currentArticulation() == Articulation::pizz);

    // Ghost (velocity below the threshold) vs normal pizz: the ghost dies within ~100 ms.
    std::vector<float> a (48000), b (48000);
    e.noteOn (33, 0.05f);
    e.render (a.data(), (int) a.size());
    e.reset();
    e.noteOn (33, 0.3f);
    e.render (b.data(), (int) b.size());
    const auto late = [] (const std::vector<float>& x) {
        double s = 0.0;
        for (size_t i = 9600; i < 14400; ++i)
            s += (double) x[i] * x[i];
        return std::sqrt (s);
    };
    CHECK (late (a) < 0.01 * late (b));
}

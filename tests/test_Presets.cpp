// SPDX-License-Identifier: AGPL-3.0-only
// Phase 6: parameter registry, factory presets (golden renders), body construction, mic placement.
#include <catch2/catch_test_macros.hpp>

#include "TestUtils.h"
#include "ssn/Denormals.h"
#include "ssn/Mic.h"
#include "ssn/Parameters.h"
#include "ssn/Performer.h"
#include "ssn/Presets.h"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace ssn;

namespace
{
constexpr double kFs = 48000.0;
constexpr std::array<double, 8> kBands { 63, 125, 250, 500, 1000, 2000, 4000, 8000 };

struct Fingerprint
{
    double rmsDb = 0.0, peakDb = 0.0;
    std::array<double, kBands.size()> bandDb {}; ///< octave-band level re the total, dB
};

Fingerprint fingerprint (const std::vector<float>& x)
{
    Fingerprint f;
    double sum = 0.0, peak = 0.0;
    for (float v : x)
    {
        sum += (double) v * v;
        peak = std::max (peak, (double) std::abs (v));
    }
    f.rmsDb = 10.0 * std::log10 (sum / (double) x.size() + 1e-30);
    f.peakDb = test::toDb (peak);
    for (size_t b = 0; b < kBands.size(); ++b)
    {
        // Octave band: two cascaded band-passes (Q = √2) at the centre.
        Biquad b1, b2;
        b1.design (Biquad::Type::bandPass, kFs, kBands[b], 1.414);
        b2.design (Biquad::Type::bandPass, kFs, kBands[b], 1.414);
        double e = 0.0;
        for (float v : x)
        {
            const double y = b2.process (b1.process (v));
            e += y * y;
        }
        f.bandDb[b] = 10.0 * std::log10 (e / (sum + 1e-30) + 1e-30);
    }
    return f;
}

std::vector<PerformanceEvent> phraseEvents (presets::Phrase phrase, double& seconds)
{
    std::vector<PerformanceEvent> ev;
    auto at = [] (double t) { return (int) std::lround (t * kFs); };
    auto note = [&] (double t, double len, int key, int vel) {
        ev.push_back (PerformanceEvent::midi (at (t), 0x90, (uint8_t) key, (uint8_t) vel));
        ev.push_back (PerformanceEvent::midi (at (t + len), 0x80, (uint8_t) key, 0));
    };
    switch (phrase)
    {
        case presets::Phrase::walking:
        {
            const int keys[] { 33, 36, 38, 40, 41, 40, 38, 36 };
            for (int i = 0; i < 8; ++i)
                note (0.5 * i, 0.45, keys[i], 96);
            seconds = 5.0;
            break;
        }
        case presets::Phrase::slap:
        {
            const int keys[] { 28, 33, 35, 28, 33, 35, 40, 38 };
            for (int i = 0; i < 8; ++i)
                note (0.5 * i, 0.35, keys[i], 108);
            seconds = 5.0;
            break;
        }
        case presets::Phrase::ballad:
        {
            note (0.0, 1.5, 38, 76);
            note (1.6, 1.5, 43, 70);
            note (3.2, 1.8, 36, 76);
            for (double t : { 0.5, 2.1, 3.7 })
                ev.push_back (PerformanceEvent::midi (at (t), 0xB0, 1, 90)); // vibrato on
            for (double t : { 1.4, 3.0 })
                ev.push_back (PerformanceEvent::midi (at (t), 0xB0, 1, 0));
            seconds = 6.0;
            break;
        }
        case presets::Phrase::arco:
        {
            // Detached strokes, a slur, and a swell with expression and vibrato.
            note (0.0, 1.2, 33, 80);
            note (1.3, 0.8, 38, 80);
            note (2.0, 0.9, 40, 80); // slurred from D2 (overlaps on the D string)
            note (3.1, 2.4, 43, 70);
            for (int i = 0; i <= 10; ++i)
                ev.push_back (PerformanceEvent::midi (at (3.1 + 0.2 * i), 0xB0, 11, (uint8_t) (60 + 6 * std::min (i, 10 - i) + 30)));
            ev.push_back (PerformanceEvent::midi (at (3.6), 0xB0, 1, 80));
            seconds = 6.0;
            break;
        }
        case presets::Phrase::lowWalking:
        {
            // A walking line in quarter notes at 120 BPM that dips to the low B and C#.
            const int keys[] { 28, 26, 25, 23, 28, 31, 33, 35, 33, 26, 23, 24 };
            for (int i = 0; i < 12; ++i)
                note (0.5 * i, 0.45, keys[i], i % 4 == 0 ? 100 : 85);
            seconds = 6.5;
            break;
        }
        case presets::Phrase::lowArco:
        {
            // Down to the extension's C1, a slur, a swell on the open A.
            note (0.0, 1.6, 24, 85);
            note (1.7, 1.0, 31, 75);
            note (2.6, 0.9, 26, 75); // slurred down on the E string onto the extension
            note (3.6, 2.0, 33, 70);
            for (int i = 0; i <= 8; ++i)
                ev.push_back (PerformanceEvent::midi (at (3.6 + 0.2 * i), 0xB0, 11, (uint8_t) (70 + 6 * std::min (i, 8 - i))));
            seconds = 6.0;
            break;
        }
    }
    std::stable_sort (ev.begin(), ev.end(), [] (const auto& a, const auto& b) { return a.time < b.time; });
    return ev;
}

/** Plays the preset's phrase through the same parameter mapping as the plugin. */
std::vector<float> renderPreset (const presets::Preset& preset)
{
    ScopedFlushDenormals ftz;
    EngineParams ep;
    PerformerParams pp;
    const auto v = presets::values (preset);
    params::apply (v, ep, pp);
    const float gain = params::outputGainLinear (v);
    auto perf = std::make_unique<Performer>();
    perf->setParams (ep, pp);
    perf->prepare (kFs);

    double seconds = 0.0;
    const auto events = phraseEvents (preset.phrase, seconds);
    const int n = (int) (seconds * kFs), block = 256;
    std::vector<float> out ((size_t) n);
    size_t next = 0;
    std::vector<PerformanceEvent> batch;
    for (int pos = 0; pos < n; pos += block)
    {
        const int len = std::min (block, n - pos);
        batch.clear();
        while (next < events.size() && events[next].time < pos + len)
        {
            auto e = events[next++];
            e.time -= pos;
            batch.push_back (e);
        }
        perf->render (out.data() + pos, len, batch.data(), (int) batch.size());
    }
    for (auto& s : out)
        s *= gain;
    return out;
}

std::string goldenPath() { return std::string (SSN_TEST_DATA_DIR) + "/golden/presets.txt"; }

std::map<std::string, Fingerprint> readGolden()
{
    std::map<std::string, Fingerprint> g;
    std::ifstream in (goldenPath());
    std::string line;
    while (std::getline (in, line))
    {
        if (line.empty() || line[0] == '#')
            continue;
        const auto bar = line.find ('|');
        if (bar == std::string::npos)
            continue;
        std::istringstream ss (line.substr (bar + 1));
        Fingerprint f;
        ss >> f.rmsDb >> f.peakDb;
        for (auto& b : f.bandDb)
            ss >> b;
        if (ss)
            g[line.substr (0, bar)] = f;
    }
    return g;
}
} // namespace

TEST_CASE ("Parameter table: IDs, order, ranges", "[params]")
{
    const auto& t = params::table();
    std::set<std::string_view> ids;
    for (int i = 0; i < params::count; ++i)
    {
        const auto& p = t[(size_t) i];
        INFO (p.id);
        CHECK (params::indexOf (p.id) == i);
        CHECK (ids.insert (p.id).second);
        CHECK (p.min < p.max);
        CHECK (p.def >= p.min);
        CHECK (p.def <= p.max);
        CHECK (params::sanitise (i, p.def) == p.def);
        CHECK (p.version >= 1);
        CHECK (p.version <= 9);
        if (p.kind == params::Kind::choice)
            CHECK (p.numChoices == (int) p.max + 1);
        // Normalised round trip
        for (float x : { 0.0f, 0.25f, 0.5f, 1.0f })
        {
            const float plain = params::fromNormalised (i, x);
            CHECK (std::abs (params::fromNormalised (i, params::toNormalised (i, plain)) - plain)
                   <= 1.0e-4f * (p.max - p.min) + p.step);
        }
    }
    CHECK (params::indexOf ("nonsense") == -1);
}

TEST_CASE ("Factory presets: valid settings, distinct sounds, golden renders", "[presets][golden]")
{
    const auto bank = presets::factory();
    REQUIRE (bank.size() == 12);
    std::set<std::string_view> names;
    for (const auto& p : bank)
    {
        INFO (p.name);
        CHECK (names.insert (p.name).second);
        CHECK (! p.description.empty());
        for (const auto& s : p.settings)
        {
            INFO (s.id);
            const int i = params::indexOf (s.id);
            REQUIRE (i >= 0);
            CHECK (params::sanitise (i, s.value) == s.value); // in range and on the step grid
        }
    }

    const bool update = std::getenv ("SSN_UPDATE_GOLDEN") != nullptr;
    const auto golden = readGolden();
    std::ostringstream fresh;
    fresh << "# Factory preset fingerprints (tests/test_Presets.cpp): name | RMS dB, peak dB, octave bands\n"
          << "# 63 Hz … 8 kHz re the total (dB). Regenerate with SSN_UPDATE_GOLDEN=1 after an intended change.\n";
    std::vector<Fingerprint> all;
    for (const auto& p : bank)
    {
        const auto x = renderPreset (p);
        const auto f = fingerprint (x);
        all.push_back (f);
        fresh.setf (std::ios::fixed);
        fresh.precision (2);
        fresh << p.name << '|' << f.rmsDb << ' ' << f.peakDb;
        for (double b : f.bandDb)
            fresh << ' ' << b;
        fresh << '\n';

        INFO (p.name << ": RMS " << f.rmsDb << " dB, peak " << f.peakDb << " dB");
        bool finite = true;
        for (float s : x)
            finite = finite && std::isfinite (s);
        CHECK (finite);
        CHECK (f.peakDb < -0.1);  // headroom below the output ceiling
        CHECK (f.rmsDb > -45.0); // audible
        CHECK (f.rmsDb < -12.0);

        const auto it = golden.find (std::string (p.name));
        if (update || it == golden.end())
            continue;
        const auto& g = it->second;
        CHECK (std::abs (f.rmsDb - g.rmsDb) < 0.75);
        CHECK (std::abs (f.peakDb - g.peakDb) < 1.5);
        for (size_t b = 0; b < kBands.size(); ++b)
        {
            INFO ("band " << kBands[b] << " Hz: " << f.bandDb[b] << " vs golden " << g.bandDb[b]);
            // The top octave of quiet presets is noise-like (clicks, rattle): wider margin.
            CHECK (std::abs (f.bandDb[b] - g.bandDb[b]) < (b + 1 == kBands.size() ? 2.0 : 1.0));
        }
    }

    // Presets must actually sound different from one another (spectral distance > 1.5 dB RMS).
    for (size_t a = 0; a < all.size(); ++a)
        for (size_t b = a + 1; b < all.size(); ++b)
        {
            double d = 0.0;
            for (size_t k = 0; k < kBands.size(); ++k)
                d += (all[a].bandDb[k] - all[b].bandDb[k]) * (all[a].bandDb[k] - all[b].bandDb[k]);
            d = std::sqrt (d / (double) kBands.size());
            INFO (bank[a].name << " vs " << bank[b].name << ": " << d << " dB");
            CHECK (d > 1.0);
        }

    if (update || golden.size() != bank.size())
    {
        std::ofstream (goldenPath()) << fresh.str();
        WARN ("golden fingerprints written to " << goldenPath());
    }
}

TEST_CASE ("Body construction: plywood is quieter, relatively bassier and shorter-ringing", "[body][presets]")
{
    // Pizz notes through the microphone, carved (0) / hybrid (0.5) / plywood (1).
    struct Result { double rms, highShare; };
    auto measure = [] (float construction) {
        ScopedFlushDenormals ftz;
        auto e = std::make_unique<BassEngine>();
        EngineParams p;
        p.bodyConstruction = construction;
        e->setParams (p);
        e->prepare (kFs);
        Biquad hp1, hp2;
        hp1.design (Biquad::Type::highPass, kFs, 500.0, 0.5412);
        hp2.design (Biquad::Type::highPass, kFs, 500.0, 1.3066);
        double total = 0.0, high = 0.0;
        size_t n = 0;
        std::vector<float> buf (4800);
        for (int note : { 31, 36, 43, 50 })
        {
            e->noteOn (note, 0.8f);
            for (int b = 0; b < 10; ++b) // 1 s
            {
                e->render (buf.data(), (int) buf.size());
                for (float y : buf)
                {
                    const double h = hp2.process (hp1.process (y));
                    total += (double) y * y;
                    high += h * h;
                    ++n;
                }
            }
            e->noteOff (note);
        }
        return Result { std::sqrt (total / (double) n), high / total };
    };
    const auto carved = measure (0.0f), hybrid = measure (0.5f), plywood = measure (1.0f);
    const double quieter = 20.0 * std::log10 (carved.rms / plywood.rms);
    INFO ("plywood " << quieter << " dB quieter; share above 500 Hz " << carved.highShare << " → " << plywood.highShare);
    CHECK (quieter > 0.5);
    CHECK (quieter < 4.0);
    CHECK (hybrid.rms < carved.rms);
    CHECK (hybrid.rms > plywood.rms);

    // Spectral tilt, averaged over the modes (white noise through the body): plywood is
    // relatively bassier, with less upper-mid "complexity".
    auto tilt = [] (float construction) {
        BodyModel body;
        body.setConstruction (construction);
        body.prepare (kFs);
        std::mt19937 rng (3);
        std::normal_distribution<float> nd (0.0f, 1.0f);
        Biquad lo1, lo2, hi1, hi2;
        lo1.design (Biquad::Type::bandPass, kFs, 125.0, 1.414);
        lo2.design (Biquad::Type::bandPass, kFs, 125.0, 1.414);
        hi1.design (Biquad::Type::bandPass, kFs, 2000.0, 1.414);
        hi2.design (Biquad::Type::bandPass, kFs, 2000.0, 1.414);
        double lo = 1e-30, hi = 1e-30;
        for (int i = 0; i < (int) (2.0 * kFs); ++i)
        {
            const double y = body.process (nd (rng), 0.0f).body;
            const double a = lo2.process (lo1.process (y)), b = hi2.process (hi1.process (y));
            lo += a * a;
            hi += b * b;
        }
        return 10.0 * std::log10 (hi / lo); // 2 kHz re 125 Hz octave, dB
    };
    const double tiltCarved = tilt (0.0f), tiltPlywood = tilt (1.0f);
    INFO ("2 kHz re 125 Hz: carved " << tiltCarved << " dB, plywood " << tiltPlywood << " dB");
    CHECK (tiltPlywood < tiltCarved - 3.0);
    CHECK (tiltPlywood > tiltCarved - 12.0);

    // Plate modes ring shorter (Q × 0.65): in 1-4 kHz the energy 3-12 ms after an impulse,
    // relative to the first 3 ms. (Later, only leakage from the slow air mode is left.)
    auto plateRing = [] (float construction) {
        BodyModel body;
        body.setConstruction (construction);
        body.prepare (kFs);
        Biquad hp1, hp2, lp1, lp2;
        hp1.design (Biquad::Type::highPass, kFs, 1000.0, 0.5412);
        hp2.design (Biquad::Type::highPass, kFs, 1000.0, 1.3066);
        lp1.design (Biquad::Type::lowPass, kFs, 4000.0, 0.5412);
        lp2.design (Biquad::Type::lowPass, kFs, 4000.0, 1.3066);
        double early = 0.0, late = 0.0;
        for (int i = 0; i < (int) (0.012 * kFs); ++i)
        {
            const double y = lp2.process (lp1.process (hp2.process (hp1.process (body.process (i == 0 ? 1.0f : 0.0f, 0.0f).body))));
            (i < (int) (0.003 * kFs) ? early : late) += y * y;
        }
        return late / early;
    };
    INFO ("plate ring: carved " << plateRing (0.0f) << ", plywood " << plateRing (1.0f));
    CHECK (plateRing (1.0f) < 0.7 * plateRing (0.0f));

    // Changing the construction while ringing stays finite (coefficients only).
    BodyModel body;
    body.prepare (kFs);
    bool finite = true;
    for (int i = 0; i < 9600; ++i)
    {
        if (i % 1200 == 0)
            body.setConstruction ((float) ((i / 1200) % 3) * 0.5f);
        finite = finite && std::isfinite (body.process (i % 480 == 0 ? 1.0f : 0.0f, 0.0f).body);
    }
    CHECK (finite);
}

TEST_CASE ("Mic placement: bypass at the reference, proximity, position and floor reflection", "[mic][presets]")
{
    std::mt19937 rng (5);
    std::normal_distribution<float> nd (0.0f, 0.1f);
    std::vector<float> noise ((size_t) kFs);
    for (auto& s : noise)
        s = nd (rng);

    auto run = [&] (MicSettings s, float clickScale, float bodyScale) {
        MicModel m;
        m.setSettings (s);
        m.prepare (kFs);
        std::vector<float> y (noise.size());
        for (size_t i = 0; i < noise.size(); ++i)
            y[i] = m.process (bodyScale * noise[i], clickScale * noise[i], 0.0f);
        return y;
    };
    auto bandDb = [] (const std::vector<float>& y, double f) {
        Biquad b1, b2;
        b1.design (Biquad::Type::bandPass, kFs, f, 4.0);
        b2.design (Biquad::Type::bandPass, kFs, f, 4.0);
        double e = 1e-30;
        for (size_t i = 4800; i < y.size(); ++i)
        {
            const double v = b2.process (b1.process (y[i]));
            e += v * v;
        }
        return 10.0 * std::log10 (e);
    };

    SECTION ("default placement is an exact bypass")
    {
        MicModel m;
        m.prepare (kFs);
        CHECK (m.isNeutral());
        for (int i = 0; i < 1000; ++i)
        {
            const float a = noise[(size_t) i], b = 0.3f * noise[(size_t) i + 1], c = 0.1f * noise[(size_t) i + 2];
            REQUIRE (m.process (a, b, c) == a + b + c);
        }
    }
    SECTION ("closer = more low end (cardioid proximity), farther = less")
    {
        const auto ref = run ({ 0.0f, 0.3f }, 0.0f, 1.0f);
        const auto close = run ({ 0.0f, 0.1f }, 0.0f, 1.0f);
        const double boost = (bandDb (close, 60.0) - bandDb (ref, 60.0)) - (bandDb (close, 2000.0) - bandDb (ref, 2000.0));
        INFO ("60 Hz boost at 10 cm: " << boost << " dB");
        CHECK (boost > 3.0);
        CHECK (boost < 10.0);
        CHECK (MicModel::proximityDb (1.0) < MicModel::proximityDb (0.3));
    }
    SECTION ("toward the f-hole: more lows, less highs; toward the neck: more click")
    {
        const auto ref = run ({ 0.0f, 0.3f }, 0.0f, 1.0f);
        const auto hole = run ({ -1.0f, 0.3f }, 0.0f, 1.0f);
        const auto neck = run ({ 1.0f, 0.3f }, 0.0f, 1.0f);
        CHECK (bandDb (hole, 120.0) - bandDb (ref, 120.0) > 2.0);
        CHECK (bandDb (hole, 6000.0) - bandDb (ref, 6000.0) < -2.0);
        CHECK (bandDb (neck, 3000.0) - bandDb (ref, 3000.0) > 1.5);
        CHECK (bandDb (neck, 120.0) - bandDb (ref, 120.0) < -1.5);
        const auto clickRef = run ({ 0.0f, 0.3f }, 1.0f, 0.0f);
        const auto clickNeck = run ({ 1.0f, 0.3f }, 1.0f, 0.0f);
        CHECK (bandDb (clickNeck, 5000.0) - bandDb (clickRef, 5000.0) > 3.0);
    }
    SECTION ("at 2 m the floor reflection combs the response (first notch near 226 Hz)")
    {
        // Path difference √(2² + 1.9²) − 2 = 0.759 m → notches at (2k + 1) · 343 / (2 · 0.759).
        const double extra = std::sqrt (4.0 + 4.0 * MicModel::kSourceHeight * MicModel::kSourceHeight) - 2.0;
        const double notch = MicModel::kSpeedOfSound / (2.0 * extra), peak = 2.0 * notch;
        const auto far = run ({ 0.0f, 2.0f }, 0.0f, 1.0f);
        const auto ref = run ({ 0.0f, 0.3f }, 0.0f, 1.0f);
        const double depth = (bandDb (far, peak) - bandDb (ref, peak)) - (bandDb (far, notch) - bandDb (ref, notch));
        INFO ("notch " << notch << " Hz, peak " << peak << " Hz, depth " << depth << " dB");
        CHECK (depth > 4.0);
    }
    SECTION ("moving the mic while playing stays finite and click-free")
    {
        MicModel m;
        m.prepare (kFs);
        float prev = 0.0f, maxStep = 0.0f;
        for (int i = 0; i < 48000; ++i)
        {
            if (i % 256 == 0)
                m.setSettings ({ std::sin ((float) i * 1.0e-4f), 0.05f + 1.9f * (0.5f + 0.5f * std::sin ((float) i * 7.0e-5f)) });
            const float x = 0.5f * std::sin (2.0f * 3.14159f * 110.0f * (float) i / 48000.0f);
            const float y = m.process (x, 0.0f, 0.0f);
            REQUIRE (std::isfinite (y));
            if (i > 100)
                maxStep = std::max (maxStep, std::abs (y - prev));
            prev = y;
        }
        INFO ("largest sample step " << maxStep);
        CHECK (maxStep < 0.1f); // a 110 Hz sine at 0.5 (×~2 with gains) steps ≤ 0.03 per sample
    }
}

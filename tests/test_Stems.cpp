// SPDX-License-Identifier: AGPL-3.0-only
// Separate pickup outputs (BassEngine::render with StemOutputs).
#include "ssn/BassEngine.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace ssn;

namespace
{
constexpr double kFs = 48000.0;

struct Take
{
    std::vector<float> main, mic, piezo, magnetic, fingerboard;
};

/** A slap note then a pizz note on the A string, with the requested stems. */
Take play (const EngineParams& p, bool withStems)
{
    BassEngine e;
    e.prepare (kFs);
    e.setParams (p);
    const size_t n = (size_t) (1.2 * kFs);
    Take t;
    t.main.assign (n, 0.0f);
    if (withStems)
        for (auto* v : { &t.mic, &t.piezo, &t.magnetic, &t.fingerboard })
            v->assign (n, 0.0f);
    auto at = [] (std::vector<float>& v, size_t i) { return v.empty() ? nullptr : v.data() + i; };
    size_t pos = 0;
    auto run = [&] (size_t count) {
        // Odd chunk sizes: stems must line up across render calls.
        while (count > 0)
        {
            const size_t c = std::min<size_t> (count, 333);
            e.render (t.main.data() + pos, (int) c,
                      StemOutputs { at (t.mic, pos), at (t.piezo, pos), at (t.magnetic, pos), at (t.fingerboard, pos) });
            pos += c;
            count -= c;
        }
    };
    run ((size_t) (0.02 * kFs));
    NoteOptions slap;
    slap.articulation = (int) Articulation::slap;
    e.noteOn (33, 0.8f, slap);
    run ((size_t) (0.5 * kFs));
    e.noteOff (33);
    e.noteOn (35, 0.7f); // pizz
    run (n - pos);
    return t;
}

double rms (const std::vector<float>& x)
{
    double s = 0.0;
    for (float v : x)
        s += (double) v * v;
    return std::sqrt (s / (double) x.size());
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        d = std::max (d, (double) std::abs (a[i] - b[i]));
    return d;
}

EngineParams only (const std::string& s)
{
    EngineParams p;
    p.pickups.mic = s == "mic" ? 1.0f : 0.0f;
    p.pickups.piezo = s == "piezo" ? 1.0f : 0.0f;
    p.pickups.magnetic = s == "magnetic" ? 1.0f : 0.0f;
    p.pickups.fingerboard = s == "fingerboard" ? 1.0f : 0.0f;
    return p;
}
} // namespace

TEST_CASE ("Stems: asking for them does not change the main output", "[stems]")
{
    EngineParams p; // default blend: mic only
    p.pickups.piezo = 0.5f;
    p.preamp.midDb = 3.0f;
    p.preamp.compression = 0.4f;
    const auto plain = play (p, false), withStems = play (p, true);
    CHECK (maxDiff (plain.main, withStems.main) == 0.0);
}

TEST_CASE ("Stems: each equals its pickup soloed at unity through a flat preamp", "[stems]")
{
    // Stems ignore the blend levels: take them from a mic-only mix with a busy preamp.
    EngineParams busy;
    busy.preamp.lowDb = 4.0f;
    busy.preamp.compression = 0.6f;
    const auto t = play (busy, true);

    for (const std::string s : { "mic", "piezo", "magnetic", "fingerboard" })
    {
        CAPTURE (s);
        const auto solo = play (only (s), false).main;
        const auto& stem = s == "mic" ? t.mic : s == "piezo" ? t.piezo : s == "magnetic" ? t.magnetic : t.fingerboard;
        CHECK (rms (stem) > 1.0e-3);
        CHECK (maxDiff (stem, solo) < 1.0e-6);
    }
}

TEST_CASE ("Stems: the magnetic stem follows the string material", "[stems]")
{
    EngineParams steel, gut;
    gut.material = MaterialId::gut;
    const double s = rms (play (steel, true).magnetic), g = rms (play (gut, true).magnetic);
    CHECK (20.0 * std::log10 (g / s) < -20.0); // a coil barely hears gut
}

TEST_CASE ("Stems: the Eco engine sends its sound to the mic stem only", "[stems]")
{
    EngineParams p;
    p.mode = EngineMode::eco;
    const auto t = play (p, true);
    CHECK (rms (t.mic) > 1.0e-3);
    CHECK (rms (t.piezo) == 0.0);
    CHECK (rms (t.magnetic) == 0.0);
    CHECK (rms (t.fingerboard) == 0.0);
}

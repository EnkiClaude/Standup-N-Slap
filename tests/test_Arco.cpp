// SPDX-License-Identifier: AGPL-3.0-only
// Arco (docs/design/arco.md): the friction solver, Helmholtz motion of the bowed string, the
// Schelleng window, strokes, slurs, bow changes, expression and the bow lifting.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TestUtils.h"
#include "ssn/BassEngine.h"
#include "ssn/BowFriction.h"
#include "ssn/BowedWaveguide.h"
#include "ssn/Performer.h"

#include <cmath>
#include <memory>
#include <vector>

using namespace ssn;

namespace
{
constexpr double kFs = 48000.0;

struct Stroke
{
    double slipsPerPeriod = 0.0, stuckFraction = 0.0;
    std::vector<float> out;
};

/** Bows one note for `seconds` and measures stick–slip over the second half. */
Stroke bowNote (int note, float velocity, EngineParams p, double seconds = 1.6)
{
    p.articulation = Articulation::arco;
    auto e = std::make_unique<BassEngine>();
    e->prepare (kFs);
    e->setParams (p);
    e->noteOn (note, velocity);
    const int s = e->stringOfNote (note);
    Stroke r;
    r.out.resize ((size_t) (seconds * kFs));
    int slips = 0, stuck = 0, n = 0;
    bool prev = true;
    for (size_t i = 0; i < r.out.size(); ++i)
    {
        e->render (&r.out[i], 1);
        const bool st = e->hybridString (s).horizontal().bowStuck();
        if (i > r.out.size() / 2)
        {
            slips += prev && ! st ? 1 : 0;
            stuck += st ? 1 : 0;
            ++n;
        }
        prev = st;
    }
    const double f0 = midiToHz (note, p.a4Hz);
    r.slipsPerPeriod = slips / (n * f0 / kFs);
    r.stuckFraction = (double) stuck / n;
    return r;
}

double rmsDb (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0.0;
    for (size_t i = a; i < b; ++i)
        s += (double) x[i] * x[i];
    return 10.0 * std::log10 (s / (double) (b - a) + 1e-30);
}
} // namespace

TEST_CASE ("Bow friction: sticking, sliding on the curve, hysteresis", "[arco]")
{
    BowFriction f;
    const float Y = 0.1f, Fn = 2.0f;
    // A small pull: the hair holds the string; the force cancels the free slip exactly.
    auto r = f.solve (0.05f, Y, Fn);
    CHECK (r.stuck);
    CHECK (r.slip == 0.0f);
    CHECK (r.force == Catch::Approx (-0.05f / Y));

    // Beyond μs·Fn it slides, and the result lies on the friction curve: slip = free + Y F.
    r = f.solve (0.5f, Y, Fn);
    REQUIRE_FALSE (r.stuck);
    CHECK (r.slip > 0.0f);
    CHECK (r.force == Catch::Approx (-Fn * BowFriction::mu (r.slip)).margin (1e-5));
    CHECK (r.slip == Catch::Approx (0.5f + Y * r.force).margin (1e-5));

    // Inside the overlap (sticking possible, and a sliding solution exists, which needs
    // Y·Fn·(μs − μd) > v0): a string already sliding keeps sliding (Friedlander's
    // hysteresis), a fresh contact sticks.
    const float Yh = 0.5f, between = 0.7f; // stick force 1.4 N < μs·Fn = 1.6 N
    BowFriction sliding;
    REQUIRE_FALSE (sliding.solve (3.0f, Yh, Fn).stuck);
    const auto keep = sliding.solve (between, Yh, Fn);
    BowFriction fresh;
    const auto start = fresh.solve (between, Yh, Fn);
    CHECK_FALSE (keep.stuck);
    CHECK (start.stuck);

    // No bow, no force.
    BowFriction off;
    r = off.solve (0.3f, Y, 0.0f);
    CHECK (r.force == 0.0f);
    CHECK (r.slip == Catch::Approx (0.3f));
}

TEST_CASE ("A bowed string settles into Helmholtz motion on every string", "[arco]")
{
    // One slip per period, sticking for about 1 − β of it (β = contact point / length).
    EngineParams p;
    for (int mat = 0; mat < 3; ++mat)
    {
        p.material = (MaterialId) mat;
        for (int note : { 28, 36, 38, 43, 50, 55 })
        {
            for (float vel : { 0.3f, 0.8f })
            {
                INFO ("material " << mat << " note " << note << " velocity " << vel);
                const auto r = bowNote (note, vel, p);
                CHECK (r.slipsPerPeriod == Catch::Approx (1.0).margin (0.12));
                CHECK (r.stuckFraction > 0.78);
                CHECK (r.stuckFraction < 0.92);
            }
        }
    }
}

TEST_CASE ("Bow force outside the Schelleng window leaves Helmholtz motion", "[arco]")
{
    EngineParams p;
    // Too light on the E string: the bow slips twice per period (the "surface" sound).
    p.bowPressure = 0.25f;
    const auto light = bowNote (28, 0.8f, p);
    CHECK (light.slipsPerPeriod > 1.6);
    // Too heavy on the G string: the period doubles or worse (raucous), so fewer than one
    // slip per nominal period.
    p.bowPressure = 1.5f;
    const auto heavy = bowNote (55, 0.8f, p);
    CHECK (heavy.slipsPerPeriod < 0.8);
}

TEST_CASE ("Arco notes are in tune, sustain and stop when the bow lifts", "[arco]")
{
    EngineParams p;
    p.articulation = Articulation::arco;
    for (int note : { 33, 43, 50 })
    {
        INFO ("note " << note);
        auto e = std::make_unique<BassEngine>();
        e->prepare (kFs);
        e->setParams (p);
        e->noteOn (note, 0.7f);
        std::vector<float> out ((size_t) (3.0 * kFs));
        e->render (out.data(), (int) (2.0 * kFs));
        const int s = e->stringOfNote (note);
        CHECK (e->isStringBowed (s));
        const float held = std::abs (e->hybridString (s).bridgeDrive()) + e->stringLevel (s);
        e->noteOff (note);
        e->render (out.data() + (size_t) (2.0 * kFs), (int) (1.0 * kFs));
        CHECK_FALSE (e->isStringBowed (s));

        // Pitch within 20 cents. Pressure flattens a bowed string a little; the amplitude of
        // the Helmholtz motion stretches it and raises the pitch (tension modulation, as
        // in the pizz glide on the E string), most on the open low strings.
        const double f0 = midiToHz (note, 440.0);
        const double period = test::estimatePeriod (out, (size_t) (1.2 * kFs), (size_t) (0.4 * kFs), kFs / f0);
        const double cents = 1200.0 * std::log2 ((kFs / period) / f0);
        CHECK (std::abs (cents) < 20.0);

        // The bowed tone sustains: the last half second before the release within 2 dB of
        // the one before it. After the release the string itself dies away (the open
        // strings it set ringing sympathetically may go on longer).
        const double a = rmsDb (out, (size_t) (1.0 * kFs), (size_t) (1.5 * kFs));
        const double b = rmsDb (out, (size_t) (1.5 * kFs), (size_t) (2.0 * kFs));
        const double tail = rmsDb (out, (size_t) (2.6 * kFs), (size_t) (3.0 * kFs));
        CHECK (std::abs (a - b) < 2.0);
        CHECK (tail < b - 12.0);
        CHECK (e->stringLevel (s) < 0.01f * held);
    }
}

TEST_CASE ("Strokes alternate, slurs keep the bow, expression shapes the level", "[arco]")
{
    EngineParams p;
    p.articulation = Articulation::arco;
    auto e = std::make_unique<BassEngine>();
    e->prepare (kFs);
    e->setParams (p);
    std::vector<float> buf (4800);

    e->noteOn (43, 0.7f); // G string open
    e->render (buf.data(), (int) buf.size());
    const float first = e->bowSpeed (3);
    REQUIRE (std::abs (first) > 0.05f);

    // A slur onto A2 on the same string: same bow, same direction, no new stroke.
    e->noteOn (45, 0.7f);
    e->noteOff (43);
    e->render (buf.data(), (int) buf.size());
    REQUIRE (e->stringOfNote (45) == 3);
    CHECK (e->bowSpeed (3) * first > 0.0f);
    CHECK (std::abs (e->bowSpeed (3)) > 0.8f * std::abs (first));

    // A detached note: the bow changes direction.
    e->noteOff (45);
    e->noteOn (45, 0.7f);
    e->render (buf.data(), (int) buf.size());
    e->render (buf.data(), (int) buf.size());
    CHECK (e->bowSpeed (3) * first < 0.0f);

    // Expression (CC11) slows the bow and the note gets quieter.
    std::vector<float> loud ((size_t) kFs), soft ((size_t) kFs);
    e->render (loud.data(), (int) loud.size());
    e->setBowExpression (0.2f);
    e->render (soft.data(), (int) soft.size());
    const double dbLoud = rmsDb (loud, loud.size() / 2, loud.size());
    const double dbSoft = rmsDb (soft, soft.size() / 2, soft.size());
    CHECK (dbSoft < dbLoud - 6.0);
}

TEST_CASE ("Arco keyswitch, a pizz on a bowed string, Eco bowing, block-size invariance", "[arco]")
{
    EngineParams p;
    auto e = std::make_unique<BassEngine>();
    e->prepare (kFs);
    e->setParams (p);
    e->noteOn (midimap::kArcoKey, 1.0f);
    CHECK (e->currentArticulation() == Articulation::arco);
    std::vector<float> buf (4800);
    e->noteOn (40, 0.7f);
    e->render (buf.data(), (int) buf.size());
    const int s = e->stringOfNote (40);
    CHECK (e->isStringBowed (s));
    // A pizz note on the same string takes the bow off.
    NoteOptions pizz;
    pizz.articulation = (int) Articulation::pizz;
    e->noteOn (40, 0.7f, pizz);
    e->render (buf.data(), (int) buf.size());
    CHECK_FALSE (e->isStringBowed (s));

    // The Eco engine bows too (the waveguide bowed string), and a pizz takes the bow off.
    p.mode = EngineMode::eco;
    p.articulation = Articulation::arco;
    e->setParams (p);
    e->noteOn (45, 0.7f);
    e->render (buf.data(), (int) buf.size());
    const int se = e->stringOfNote (45);
    CHECK (e->isStringBowed (se));
    double peak = 0.0;
    for (float v : buf)
        peak = std::max (peak, (double) std::abs (v));
    CHECK (peak > 1.0e-3);
    e->noteOn (45, 0.7f, pizz);
    e->render (buf.data(), (int) buf.size());
    CHECK_FALSE (e->isStringBowed (se));

    // Sample-accurate: the same arco phrase in blocks of 1 and 512 samples is identical.
    auto render = [] (int block) {
        EngineParams q;
        q.articulation = Articulation::arco;
        auto en = std::make_unique<BassEngine>();
        en->prepare (kFs);
        en->setParams (q);
        std::vector<float> out (24000);
        en->noteOn (36, 0.8f);
        for (size_t i = 0; i < out.size(); i += (size_t) block)
        {
            if (i == 12288)
                en->noteOn (38, 0.6f);
            en->render (out.data() + i, (int) std::min ((size_t) block, out.size() - i));
        }
        return out;
    };
    CHECK (render (1) == render (512));
}

TEST_CASE ("Bowed attacks speak promptly", "[arco]")
{
    // Helmholtz motion within 0.5 s, and within 0.9 s on the open E and A strings (the
    // slowest to speak, most at loud dynamics), with the default constant-acceleration
    // stroke. Most notes settle within 0.25 s (docs/design/arco.md).
    EngineParams p;
    p.articulation = Articulation::arco;
    for (int mat = 0; mat < 3; ++mat)
    {
        p.material = (MaterialId) mat;
        for (int note : { 28, 33, 38, 43, 50 })
        {
            for (float vel : { 0.3f, 0.6f, 0.9f })
            {
                INFO ("material " << mat << " note " << note << " velocity " << vel);
                auto e = std::make_unique<BassEngine>();
                e->prepare (kFs);
                e->setParams (p);
                e->noteOn (note, vel);
                const int s = e->stringOfNote (note);
                const double start = note <= 33 ? 0.9 : 0.5, length = 0.25;
                int slips = 0;
                bool prev = true;
                float y;
                for (int i = 0; i < (int) ((start + length) * kFs); ++i)
                {
                    e->render (&y, 1);
                    const bool st = e->hybridString (s).horizontal().bowStuck();
                    if (i >= (int) (start * kFs))
                        slips += prev && ! st ? 1 : 0;
                    prev = st;
                }
                const double perPeriod = slips / (length * midiToHz (note, 440.0));
                CHECK (perPeriod == Catch::Approx (1.0).margin (0.15));
            }
        }
    }
}

TEST_CASE ("Sustain easing waits for Helmholtz motion", "[arco]")
{
    // Easing the bow off during a rough attack kept a loud synthetic-string G1 from catching for 1.1 s
    // (0.22 s without easing); it now waits for steady slips.
    EngineParams p;
    p.articulation = Articulation::arco;
    p.material = MaterialId::synthetic;
    auto e = std::make_unique<BassEngine>();
    e->prepare (kFs);
    e->setParams (p);
    e->noteOn (31, 0.9f);
    const int s = e->stringOfNote (31);
    const double start = 0.4, length = 0.2;
    int slips = 0;
    bool prev = true;
    float y;
    for (int i = 0; i < (int) ((start + length) * kFs); ++i)
    {
        e->render (&y, 1);
        const bool st = e->hybridString (s).horizontal().bowStuck();
        if (i >= (int) (start * kFs))
            slips += prev && ! st ? 1 : 0;
        prev = st;
    }
    CHECK (slips / (length * midiToHz (31, 440.0)) == Catch::Approx (1.0).margin (0.1));
}

TEST_CASE ("Spiccato, tremolo and col legno", "[arco]")
{
    struct Run
    {
        std::vector<float> out, drive;
        int bowChanges = 0;
        double bowOff = -1.0;
        bool activeAtEnd = false;
    };
    auto run = [] (Articulation art, int note, float velocity, float tremoloRate = 10.0f) {
        auto e = std::make_unique<BassEngine>();
        e->prepare (kFs);
        EngineParams p;
        p.articulation = art;
        p.tremoloRate = tremoloRate;
        e->setParams (p);
        e->noteOn (note, velocity);
        const int s = e->stringOfNote (note);
        Run r;
        r.out.resize ((size_t) (1.5 * kFs));
        r.drive.resize (r.out.size());
        float prev = 0.0f;
        for (size_t i = 0; i < r.out.size(); ++i)
        {
            e->render (&r.out[i], 1);
            r.drive[i] = e->hybridString (s).bridgeDrive();
            const float sp = e->bowSpeed (s);
            if (sp != 0.0f && prev != 0.0f && (sp > 0.0f) != (prev > 0.0f))
                ++r.bowChanges;
            prev = sp;
            if (r.bowOff < 0.0 && i > 100 && ! e->isStringBowed (s))
                r.bowOff = (double) i / kFs;
        }
        r.activeAtEnd = e->isStringActive (s);
        return r;
    };
    auto cents = [] (const std::vector<float>& x, int note, size_t at) {
        const double f = midiToHz (note, 440.0);
        return 1200.0 * std::log2 ((kFs / test::estimatePeriod (x, at, 9600, kFs / f)) / f);
    };

    SECTION ("spiccato: a short stroke, then the string rings while the note is held")
    {
        for (float v : { 0.2f, 1.0f })
        {
            const auto r = run (Articulation::spiccato, 40, v);
            CHECK (r.bowOff > BassEngine::kSpiccatoShortest);
            CHECK (r.bowOff < BassEngine::kSpiccatoLongest + 0.06); // the stroke, then the lift
            CHECK (r.activeAtEnd);
            CHECK (std::abs (cents (r.drive, 40, 12000)) < 15.0);
        }
        // Harder strokes are shorter.
        CHECK (run (Articulation::spiccato, 45, 1.0f).bowOff < run (Articulation::spiccato, 45, 0.2f).bowOff);
    }
    SECTION ("tremolo: bow changes at the tremolo rate, a sustained tone")
    {
        for (float rate : { 6.0f, 10.0f, 16.0f })
        {
            CAPTURE (rate);
            const auto r = run (Articulation::tremolo, 45, 0.7f, rate);
            CHECK (std::abs (r.bowChanges - (int) (1.5 * rate)) <= 2);
            CHECK (rmsDb (r.out, 48000, 72000) > rmsDb (r.out, 24000, 48000) - 3.0);
            // Fast tremolo on a low string never settles into Helmholtz motion (it is grainy on
            // a real bass too): pitch is checked at the slower rates.
            if (rate <= 10.0f)
                CHECK (std::abs (cents (r.drive, 45, 36000)) < 20.0);
        }
    }
    SECTION ("ricochet: a thrown spiccato bounces Ricochet times, each bounce sooner")
    {
        for (int bounces : { 3, 5 })
        {
            CAPTURE (bounces);
            auto e = std::make_unique<BassEngine>();
            e->prepare (kFs);
            EngineParams p;
            p.articulation = Articulation::spiccato;
            p.ricochetBounces = bounces;
            e->setParams (p);
            e->noteOn (45, 0.8f);
            const int s = e->stringOfNote (45);
            std::vector<int> landings;
            bool prev = false;
            float y = 0.0f;
            for (int i = 0; i < (int) kFs; ++i)
            {
                e->render (&y, 1);
                const bool bowed = e->hybridString (s).horizontal().isBowed();
                if (bowed && ! prev)
                    landings.push_back (i);
                prev = bowed;
            }
            REQUIRE ((int) landings.size() == bounces);
            for (size_t k = 2; k < landings.size(); ++k)
                CHECK (landings[k] - landings[k - 1] < landings[k - 1] - landings[k - 2]);
            CHECK (e->isStringActive (s)); // the string rings on after the last bounce
        }

        // Released in the air between bounces: the bow is left at rest, not frozen mid-swing
        // (the next stroke would start from a stale speed).
        for (int engine : { 0, 1 })
        {
            CAPTURE (engine);
            auto e = std::make_unique<BassEngine>();
            e->prepare (kFs);
            EngineParams p;
            p.mode = (EngineMode) engine;
            p.articulation = Articulation::spiccato;
            p.ricochetBounces = 4;
            e->setParams (p);
            e->noteOn (45, 0.8f);
            const int s = e->stringOfNote (45);
            std::vector<float> out (2400); // 50 ms: past the first contact, in the air
            e->render (out.data(), (int) out.size());
            REQUIRE_FALSE (e->isStringBowed (s));
            e->noteOff (45);
            e->render (out.data(), 64);
            CHECK (e->bowSpeed (s) == 0.0f);
        }

        // A pizz between bounces stops the ricochet: the bow does not land again.
        for (int engine : { 0, 1 })
        {
            CAPTURE (engine);
            auto e = std::make_unique<BassEngine>();
            e->prepare (kFs);
            EngineParams p;
            p.mode = (EngineMode) engine;
            p.articulation = Articulation::spiccato;
            p.ricochetBounces = 6;
            e->setParams (p);
            e->noteOn (45, 0.8f);
            const int s = e->stringOfNote (45);
            std::vector<float> out (2400); // 50 ms: the bow is in the air
            e->render (out.data(), (int) out.size());
            NoteOptions pizz;
            pizz.articulation = (int) Articulation::pizz;
            e->noteOn (45, 0.8f, pizz); // retriggered without a note-off
            REQUIRE (e->stringOfNote (45) == s);
            bool bowed = false;
            float y = 0.0f;
            for (int i = 0; i < (int) kFs / 2; ++i)
            {
                e->render (&y, 1);
                bowed = bowed || e->isStringBowed (s);
            }
            CHECK_FALSE (bowed);
        }
    }
    SECTION ("col legno: a quiet, pitched knock with no bow on the string")
    {
        for (int note : { 33, 40, 50, 62 })
        {
            CAPTURE (note);
            const auto r = run (Articulation::colLegno, note, 0.8f);
            const auto pizz = run (Articulation::pizz, note, 0.8f);
            CHECK (r.bowOff < 0.01); // never bowed
            CHECK (std::abs (cents (r.drive, note, 4800)) < 10.0);
            CHECK (rmsDb (r.out, 0, 4800) < rmsDb (pizz.out, 0, 4800) - 6.0);
            CHECK (rmsDb (r.out, 0, 4800) > rmsDb (pizz.out, 0, 4800) - 25.0);
        }
    }
}

TEST_CASE ("Eco engine: the waveguide bowed string", "[arco][eco]")
{
    // Helmholtz motion: one slip per period on every string (97 of 99 notes, pressures and
    // velocities settle, docs/design/arco.md §5), sticking for most of the period.
    for (int note : { 28, 33, 40, 45, 50, 62 })
    {
        CAPTURE (note);
        auto e = std::make_unique<BassEngine>();
        e->prepare (kFs);
        EngineParams p;
        p.mode = EngineMode::eco;
        p.articulation = Articulation::arco;
        e->setParams (p);
        e->noteOn (note, 0.6f);
        const int s = e->stringOfNote (note);
        int slips = 0, stuck = 0, n = 0;
        bool prev = true;
        float out = 0.0f;
        for (int i = 0; i < (int) (1.5 * kFs); ++i)
        {
            e->render (&out, 1);
            const bool st = e->ecoBowedString (s).isStuck();
            if (i > (int) (0.75 * kFs))
            {
                slips += prev && ! st ? 1 : 0;
                stuck += st ? 1 : 0;
                ++n;
            }
            prev = st;
        }
        const double perPeriod = slips / (n * midiToHz (note, 440.0) / kFs);
        CHECK (perPeriod > 0.9);
        CHECK (perPeriod < 1.1);
        CHECK ((double) stuck / n > 0.6);
    }

    // In the engine: in tune, sustained, about as loud as the Eco pluck, released at note-off.
    for (int note : { 28, 40, 50, 62 })
    {
        CAPTURE (note);
        auto level = [note] (Articulation art, std::vector<float>& out) {
            auto e = std::make_unique<BassEngine>();
            e->prepare (kFs);
            EngineParams p;
            p.mode = EngineMode::eco;
            p.articulation = art;
            e->setParams (p);
            e->noteOn (note, 0.8f);
            out.assign ((size_t) (1.5 * kFs), 0.0f);
            e->render (out.data(), (int) kFs);
            e->noteOff (note);
            e->render (out.data() + (size_t) kFs, (int) (out.size() - (size_t) kFs));
        };
        std::vector<float> bowed, plucked;
        level (Articulation::arco, bowed);
        level (Articulation::pizz, plucked);
        const double f = midiToHz (note, 440.0);
        const double cents = 1200.0 * std::log2 ((kFs / test::estimatePeriod (bowed, 30000, 9600, kFs / f)) / f);
        CHECK (std::abs (cents) < 5.0);
        const double held = rmsDb (bowed, 36000, 48000);
        CHECK (held > rmsDb (bowed, 12000, 24000) - 3.0);              // sustains
        CHECK (std::abs (held - rmsDb (plucked, 0, 4800)) < 8.0);      // pluck-like level
        CHECK (rmsDb (bowed, 60000, 72000) < held - 30.0);             // stops after release
    }
}

TEST_CASE ("Eco engine: col legno is a quiet strike, not a pluck", "[arco][eco]")
{
    for (int note : { 33, 50 })
    {
        CAPTURE (note);
        double level[2];
        for (int k = 0; k < 2; ++k)
        {
            auto e = std::make_unique<BassEngine>();
            e->prepare (kFs);
            EngineParams p;
            p.mode = EngineMode::eco;
            p.articulation = k == 0 ? Articulation::pizz : Articulation::colLegno;
            e->setParams (p);
            e->noteOn (note, 0.8f);
            std::vector<float> out (4800);
            e->render (out.data(), (int) out.size());
            level[k] = rmsDb (out, 0, out.size());
        }
        CHECK (level[1] < level[0] - 6.0);
        CHECK (level[1] > level[0] - 25.0);
    }
}

TEST_CASE ("Bowed stopped notes stay in tune (sustain easing)", "[arco]")
{
    // Near the force limit a bowed string goes flat; the bow lightens after the attack.
    double sum = 0.0;
    int n = 0;
    for (int mat = 0; mat < 3; ++mat)
        for (int note : { 50, 55, 62, 67 })
        {
            CAPTURE (mat, note);
            auto e = std::make_unique<BassEngine>();
            e->prepare (kFs);
            EngineParams p;
            p.articulation = Articulation::arco;
            p.material = (MaterialId) mat;
            p.sympathetic = 0.0f; // the open strings' partials would pull the estimate
            e->setParams (p);
            e->noteOn (note, 0.6f);
            std::vector<float> out ((size_t) (1.6 * kFs));
            e->render (out.data(), (int) out.size());
            const double f = midiToHz (note, 440.0);
            double best = 0.0, cents = 0.0;
            for (double c = -80.0; c <= 80.0; c += 1.0)
            {
                const double a = test::toneAmplitude (out, (size_t) (0.8 * kFs), (size_t) (0.8 * kFs), f * std::exp2 (c / 1200.0), kFs);
                if (a > best)
                {
                    best = a;
                    cents = c;
                }
            }
            CHECK (std::abs (cents) < 20.0);
            sum += std::abs (cents);
            ++n;
        }
    CHECK (sum / n < 8.0);
}

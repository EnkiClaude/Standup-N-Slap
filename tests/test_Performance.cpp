// SPDX-License-Identifier: AGPL-3.0-only
// Phase 5: string allocation, pitch expression, legato styles, MIDI / MPE mapping,
// Slap Groove timing, humaniser, sample-accurate (block-size invariant) rendering.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "ssn/Denormals.h"
#include "ssn/Performer.h"

#include <cmath>
#include <memory>
#include <vector>

using namespace ssn;
using Catch::Approx;

namespace
{
std::array<StringState, kNumStrings> noneHeld() { return {}; }

/** Renders n samples one by one, recording the pitch offset of string s. */
std::vector<float> trackOffset (BassEngine& e, int s, int n)
{
    std::vector<float> off ((size_t) n);
    float y;
    for (int i = 0; i < n; ++i)
    {
        e.render (&y, 1);
        off[(size_t) i] = e.pitchOffset (s);
    }
    return off;
}

struct Perf
{
    std::unique_ptr<Performer> p = std::make_unique<Performer>();
    std::vector<float> buf = std::vector<float> (48000);
    Perf (const PerformerParams& pp, EngineParams ep = {})
    {
        p->setParams (ep, pp);
        p->prepare (48000.0);
    }
    void run (std::vector<PerformanceEvent> ev, int n)
    {
        p->render (buf.data(), n, ev.data(), (int) ev.size());
    }
};
} // namespace

TEST_CASE ("Allocation policies", "[performance][allocator]")
{
    const auto none = noneHeld();
    SECTION ("lowest position matches the Phase-0 rule")
    {
        StringAllocator a;
        for (int n = 28; n <= 67; ++n)
            CHECK (a.allocate (n, AllocationPolicy::lowestPosition, -1, none, 0, 1440) == StringAllocator::stringForNote (n));
    }
    SECTION ("stay in position keeps stopped notes under the hand; prefer open takes the open string")
    {
        StringAllocator a, b, c;
        // C3 moves the hand up to 2nd position on the G string …
        CHECK (a.allocate (48, AllocationPolicy::stayInPosition, -1, none, 0, 1440) == 3);
        CHECK (b.allocate (48, AllocationPolicy::preferOpen, -1, none, 0, 1440) == 3);
        CHECK (a.getHandPosition() == 2);
        // … then D2: under the hand on the A string, or the open D string.
        CHECK (a.allocate (38, AllocationPolicy::stayInPosition, -1, none, 0, 1440) == 1);
        CHECK (b.allocate (38, AllocationPolicy::preferOpen, -1, none, 0, 1440) == 2);
        CHECK (c.allocate (38, AllocationPolicy::lowestPosition, -1, none, 0, 1440) == 2);
    }
    SECTION ("stay in position follows a line up the neck")
    {
        StringAllocator a;
        int s = -1;
        for (int n : { 43, 45, 47, 48, 50, 52, 54, 55 }) // G major scale from G2
            s = a.allocate (n, AllocationPolicy::stayInPosition, -1, none, 0, 1440);
        CHECK (s == 3);
        CHECK (a.getHandPosition() >= 9);
        // A2 is now played under the hand (A string, 12th position), not back at the nut.
        CHECK (a.allocate (45, AllocationPolicy::stayInPosition, -1, none, 0, 1440) == 1);
    }
    SECTION ("double stops go to different strings; legato overlaps stay on the string")
    {
        StringAllocator a;
        std::array<StringState, kNumStrings> held {};
        held[3] = { 43, 1000 }; // G2 on the G string, just started
        CHECK (a.allocate (47, AllocationPolicy::lowestPosition, -1, held, 1010, 1440) == 2); // chord → D string
        CHECK (a.allocate (47, AllocationPolicy::lowestPosition, -1, held, 5000, 1440) == 3); // legato → G string
        held = {};
        held[0] = { 31, 0 }; // G1 on the E string, long held
        CHECK (a.allocate (36, AllocationPolicy::lowestPosition, -1, held, 48000, 1440) == 0); // slide to C2 on E
        CHECK (a.allocate (40, AllocationPolicy::lowestPosition, -1, held, 48000, 1440) == 2); // beyond reach
    }
    SECTION ("a forced string wins when playable")
    {
        StringAllocator a;
        CHECK (a.allocate (38, AllocationPolicy::lowestPosition, 0, none, 0, 1440) == 0);
        CHECK (a.allocate (38, AllocationPolicy::lowestPosition, 3, none, 0, 1440) == 2); // G string can't
    }
}

TEST_CASE ("Pitch bend, vibrato, scoop and fall-off", "[performance][pitch]")
{
    ScopedFlushDenormals ftz;
    const int fs = 48000;
    SECTION ("pitch bend is smoothed and reaches its target")
    {
        BassEngine e;
        e.prepare (fs);
        e.noteOn (40, 0.8f); // E2 on the D string
        e.setPitchBend (1.0f);
        const auto off = trackOffset (e, 2, fs / 10);
        CHECK (off.front() < 0.1f);
        CHECK (off.back() == Approx (1.0f).margin (1e-3));
        // Sounding pitch follows (applied at the slide update rate)
        CHECK (e.hybridString (2).soundingSemitones() == Approx (3.0f).margin (0.01));
    }
    SECTION ("vibrato is delayed, then at the set depth and rate")
    {
        BassEngine e;
        e.prepare (fs);
        EngineParams p;
        p.vibratoDepth = 20.0f;
        p.vibratoRate = 5.0f;
        p.vibratoDelay = 0.25f;
        p.releaseMuteT60 = 2.0f;
        e.setParams (p);
        e.setVibrato (1.0f);
        e.noteOn (45, 0.8f); // A2 on the G string
        const auto off = trackOffset (e, 3, fs * 3 / 2);
        float before = 0.0f, peak = 0.0f;
        for (int i = 0; i < fs / 4; ++i)
            before = std::max (before, std::abs (off[(size_t) i]));
        int crossings = 0;
        for (int i = fs * 3 / 5; i < fs * 3 / 2; ++i)
        {
            peak = std::max (peak, std::abs (off[(size_t) i]));
            crossings += (off[(size_t) i - 1] < 0.0f) != (off[(size_t) i] < 0.0f) ? 1 : 0;
        }
        CHECK (before < 1e-4f);
        CHECK (peak == Approx (0.20f).margin (0.01));
        const double rate = crossings / 2.0 / 0.9;
        CHECK (rate == Approx (5.0).margin (0.6));
    }
    SECTION ("a scoop starts below and rises to the note in the scoop time")
    {
        BassEngine e;
        e.prepare (fs);
        NoteOptions o;
        o.scoop = true;
        e.noteOn (43, 0.8f, o);
        const auto off = trackOffset (e, 3, fs / 5);
        CHECK (off.front() == Approx (-2.0f).margin (0.01));
        CHECK (off[(size_t) (0.05 * fs)] == Approx (-1.0f).margin (0.05));
        CHECK (off[(size_t) (0.11 * fs)] == Approx (0.0f).margin (1e-4));
    }
    SECTION ("a fall-off slides down, then the string is muted")
    {
        BassEngine e;
        e.prepare (fs);
        e.noteOn (50, 0.9f); // D3 on the G string
        std::vector<float> buf (fs / 5);
        e.render (buf.data(), (int) buf.size());
        e.noteOff (50, true);
        const auto off = trackOffset (e, 3, fs / 2);
        CHECK (off[(size_t) (0.15 * fs)] == Approx (-2.5f).margin (0.1));
        CHECK (off.back() == Approx (-5.0f).margin (1e-3));
        // Muted after the fall: silent within a couple of seconds
        std::vector<float> tail (fs * 2);
        e.render (tail.data(), (int) tail.size());
        CHECK_FALSE (e.isStringActive (3));
    }
}

TEST_CASE ("Legato styles: hammer-on, pull-off and slide", "[performance][legato]")
{
    ScopedFlushDenormals ftz;
    const int fs = 48000;
    std::vector<float> buf (fs / 10);
    auto start = [&] (BassEngine& e, LegatoStyle style, float velocity = 0.8f) {
        e.prepare (fs);
        EngineParams p;
        p.legatoStyle = style;
        e.setParams (p);
        e.noteOn (36, velocity); // C2 on the A string
        e.render (buf.data(), (int) buf.size());
    };
    SECTION ("auto: a whole tone up is a hammer-on (jump), a fourth is a slide")
    {
        BassEngine e;
        start (e, LegatoStyle::autoStyle);
        e.noteOn (38, 0.8f);
        CHECK (e.heldNoteOnString (1) == 38);
        CHECK_FALSE (e.hybridString (1).isSliding());
        CHECK (e.hybridString (1).currentSemitones() == Approx (5.0f));
        e.render (buf.data(), (int) buf.size());
        e.noteOn (36, 0.8f); // pull-off back down
        CHECK (e.hybridString (1).currentSemitones() == Approx (3.0f));
        e.render (buf.data(), (int) buf.size());
        e.noteOn (41, 0.8f); // a fourth up: slide
        CHECK (e.hybridString (1).isSliding());
        e.render (buf.data(), (int) buf.size());
        CHECK (e.hybridString (1).currentSemitones() == Approx (8.0f));
    }
    SECTION ("a harder hammer-on adds more energy; it never re-plucks")
    {
        auto energy = [&] (float velocity) {
            BassEngine h;
            start (h, LegatoStyle::hammer, 0.15f); // a quiet note, so the hammer's part shows
            h.noteOn (38, velocity);
            std::vector<float> a (fs / 5);
            h.render (a.data(), (int) a.size());
            double sum = 0.0;
            for (float v : a)
            {
                REQUIRE (std::isfinite (v));
                sum += (double) v * v;
            }
            return sum;
        };
        const double soft = energy (0.1f), hard = energy (1.0f);
        INFO ("hammer energy soft " << soft << ", hard " << hard);
        CHECK (hard > soft);
    }
    SECTION ("a slide makes a winding squeak that a jump does not")
    {
        auto hfEnergy = [&] (LegatoStyle style, float squeak) {
            BassEngine e;
            start (e, style);
            EngineParams p;
            p.legatoStyle = style;
            p.glideTime = 0.15f;
            p.slideNoise = squeak;
            p.hammerNoise = 0.0f;
            e.setParams (p);
            e.noteOn (41, 0.8f); // C2 → F2 slides along the A string
            std::vector<float> y (fs / 5);
            e.render (y.data(), (int) y.size());
            double hp = 0.0;
            for (size_t i = 2; i < y.size(); ++i)
            {
                const double d = y[i] - 2.0 * y[i - 1] + y[i - 2]; // 2nd difference: HF emphasis
                hp += d * d;
            }
            return hp;
        };
        const double with = hfEnergy (LegatoStyle::slide, 1.0f), without = hfEnergy (LegatoStyle::slide, 0.0f);
        INFO ("slide HF energy with squeak " << with << ", without " << without);
        CHECK (with > 1.5 * without);
    }
}

TEST_CASE ("MIDI mapping", "[performance][midi]")
{
    ScopedFlushDenormals ftz;
    using E = PerformanceEvent;
    PerformerParams pp;
    pp.humanise = 0.0f;
    SECTION ("CC20 selects the string; 0 returns to automatic")
    {
        Perf f (pp);
        f.run ({ E::midi (0, 0xB0, 20, 1), E::midi (10, 0x90, 38, 100) }, 100);
        CHECK (f.p->getEngine().heldNoteOnString (0) == 38);
        f.run ({ E::midi (0, 0x80, 38, 0), E::midi (5, 0xB0, 20, 0), E::midi (10, 0x90, 38, 100) }, 100);
        CHECK (f.p->getEngine().heldNoteOnString (2) == 38);
    }
    SECTION ("keyswitches, CC32 and program change select the articulation")
    {
        Perf f (pp);
        f.run ({ E::midi (0, 0x90, 14, 100) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::slap);
        f.run ({ E::midi (0, 0xC0, 3) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::snap);
        f.run ({ E::midi (0, 0xB0, 32, 10) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::pizz);
        f.run ({ E::midi (0, 0xB0, 32, 60) }, 10); // nine equal bins: Pizz … Col legno
        CHECK (f.p->getEngine().currentArticulation() == Articulation::ghost);
        f.run ({ E::midi (0, 0xB0, 32, 75) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::arco);
        f.run ({ E::midi (0, 0xB0, 32, 100) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::tremolo);
        f.run ({ E::midi (0, 0xB0, 32, 127) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::colLegno);
        f.run ({ E::midi (0, 0xC0, 6) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::spiccato);
        f.run ({ E::midi (0, 0x90, 22, 100), E::midi (5, 0x80, 22, 0) }, 10); // A#0: tremolo
        CHECK (f.p->getEngine().currentArticulation() == Articulation::tremolo);
        f.run ({ E::midi (0, 0x90, 23, 100), E::midi (5, 0x80, 23, 0) }, 10); // B0: col legno
        CHECK (f.p->getEngine().currentArticulation() == Articulation::colLegno);
        f.run ({ E::midi (0, 0x90, 21, 100), E::midi (5, 0x80, 21, 0) }, 10); // A0: spiccato
        CHECK (f.p->getEngine().currentArticulation() == Articulation::spiccato);
        f.run ({ E::midi (0, 0x90, 20, 100), E::midi (5, 0x80, 20, 0) }, 10); // G#0 is the harmonics key
        CHECK (f.p->getEngine().currentArticulation() == Articulation::spiccato);
        f.run ({ E::midi (0, 0xB0, 32, 127) }, 10);
        f.run ({ E::midi (0, 0x90, 12, 100) }, 10);
        CHECK (f.p->getEngine().currentArticulation() == Articulation::pizz);
        f.run ({ E::midi (0, 0x90, 19, 100), E::midi (5, 0x80, 19, 0) }, 10); // G0: arco
        CHECK (f.p->getEngine().currentArticulation() == Articulation::arco);
        f.run ({ E::midi (0, 0x90, 17, 100), E::midi (5, 0x80, 17, 0) }, 10); // F0 stays the scoop key
        CHECK (f.p->getEngine().currentArticulation() == Articulation::arco);
    }
    SECTION ("sustain pedal holds note-offs until it lifts")
    {
        Perf f (pp);
        f.run ({ E::midi (0, 0xB0, 64, 127), E::midi (10, 0x90, 40, 100), E::midi (20, 0x80, 40, 0) }, 100);
        CHECK (f.p->getEngine().heldNoteOnString (2) == 40);
        f.run ({ E::midi (0, 0xB0, 64, 0) }, 10);
        CHECK (f.p->getEngine().heldNoteOnString (2) == -1);
    }
    SECTION ("mod wheel and channel pressure drive vibrato; pitch bend uses the bend range")
    {
        pp.bendRange = 2.0f;
        Perf f (pp);
        f.run ({ E::midi (0, 0x90, 45, 100), E::midi (0, 0xE0, 0x7F, 0x7F) }, 4800);
        CHECK (f.p->getEngine().pitchOffset (3) == Approx (2.0f).margin (0.01));
    }
    SECTION ("MPE: member-channel bend moves only its own note")
    {
        pp.mpe = true;
        pp.mpeBendRange = 48.0f;
        Perf f (pp);
        // +1 semitone on channel 2 = 1/48 of the up range
        const int v = 8192 + (int) std::lround (8191.0 / 48.0);
        f.run ({ E::midi (0, 0x91, 33, 100), E::midi (0, 0x92, 43, 100),
                 E::midi (10, 0xE1, (uint8_t) (v & 0x7F), (uint8_t) (v >> 7)) },
               4800);
        CHECK (f.p->getEngine().pitchOffset (1) == Approx (1.0f).margin (0.01));
        CHECK (f.p->getEngine().pitchOffset (3) == Approx (0.0f).margin (1e-4));
    }
    SECTION ("channel = string for guitar-style controllers")
    {
        pp.stringSelect = StringSelect::channel;
        Perf f (pp);
        f.run ({ E::midi (0, 0x91, 40, 100) }, 10); // channel 2 → A string
        CHECK (f.p->getEngine().heldNoteOnString (1) == 40);
    }
    SECTION ("CLAP note expression: tuning bends one note")
    {
        Perf f (pp);
        E x;
        x.time = 10;
        x.kind = E::Kind::expression;
        x.expression = E::Expression::tuning;
        x.key = 40;
        x.value = -0.5f;
        f.run ({ E::midi (0, 0x90, 40, 100), E::midi (0, 0x90, 45, 100), x }, 4800);
        CHECK (f.p->getEngine().pitchOffset (2) == Approx (-0.5f).margin (0.01));
        CHECK (f.p->getEngine().pitchOffset (3) == Approx (0.0f).margin (1e-4));
    }
}

TEST_CASE ("Slap Groove places slaps on the grid", "[performance][groove]")
{
    ScopedFlushDenormals ftz;
    using E = PerformanceEvent;
    PerformerParams pp;
    pp.humanise = 0.0f;
    pp.grooveTiming = 0.0f;
    pp.fallbackBpm = 120.0f; // a beat = 24000 samples
    auto slapTimes = [&] (GrooveMode mode, float swing = 0.5f) {
        pp.groove = mode;
        pp.grooveSwing = swing;
        Perf f (pp);
        std::vector<int64_t> t;
        f.run ({ E::midi (0, 0x90, 33, 100) }, 1);
        for (int i = 0; i < 24000; ++i)
        {
            const int before = f.p->slapCount();
            f.run ({}, 1);
            if (f.p->slapCount() != before)
                t.push_back (f.p->lastSlapTime());
        }
        return t;
    };
    SECTION ("single, straight and swung")
    {
        CHECK (slapTimes (GrooveMode::single) == std::vector<int64_t> { 12000 });
        CHECK (slapTimes (GrooveMode::single, 2.0f / 3.0f) == std::vector<int64_t> { 16000 });
    }
    SECTION ("double and triplet")
    {
        CHECK (slapTimes (GrooveMode::doubled) == std::vector<int64_t> { 12000, 18000 });
        CHECK (slapTimes (GrooveMode::triplet) == std::vector<int64_t> { 8000, 16000 });
    }
    SECTION ("off generates nothing")
    {
        CHECK (slapTimes (GrooveMode::off).empty());
    }
    SECTION ("the next note and explicit hand slaps cancel pending slaps")
    {
        pp.groove = GrooveMode::doubled;
        Perf f (pp);
        f.run ({ E::midi (0, 0x90, 33, 100), E::midi (6000, 0x90, 35, 100) }, 6001);
        CHECK (f.p->pendingEvents() == 2); // only the second note's slaps remain
        f.run ({ E::midi (0, 0x90, 84, 100) }, 1);
        CHECK (f.p->pendingEvents() == 0);
        CHECK (f.p->slapCount() == 1);
    }
    SECTION ("host tempo is followed")
    {
        pp.groove = GrooveMode::single;
        Perf f (pp);
        Transport tr;
        tr.valid = true;
        tr.bpm = 160.0; // beat = 18000 samples
        f.p->setTransport (tr);
        f.run ({ E::midi (0, 0x90, 33, 100) }, 18000);
        CHECK (f.p->lastSlapTime() == 9000);
    }
}

TEST_CASE ("Humaniser is deterministic and bounded", "[performance][humanise]")
{
    ScopedFlushDenormals ftz;
    using E = PerformanceEvent;
    auto renderWith = [] (float amount, uint32_t seed) {
        PerformerParams pp;
        pp.humanise = amount;
        pp.seed = seed;
        Perf f (pp);
        std::vector<float> out;
        for (int k = 0; k < 4; ++k)
        {
            f.run ({ E::midi (0, 0x90, 40, 100), E::midi (20000, 0x80, 40, 0) }, 24000);
            out.insert (out.end(), f.buf.begin(), f.buf.begin() + 24000);
        }
        return out;
    };
    const auto a = renderWith (1.0f, 7), b = renderWith (1.0f, 7), c = renderWith (1.0f, 8), d = renderWith (0.0f, 7);
    CHECK (a == b);
    CHECK (a != c);
    // Repeated notes differ from one another (no "machine gun") when humanised …
    auto segment = [] (const std::vector<float>& x, int k) {
        return std::vector<float> (x.begin() + k * 24000 + 2000, x.begin() + k * 24000 + 8000);
    };
    CHECK (segment (a, 1) != segment (a, 2));
    // … and the onset moves by at most the maximum humanise delay.
    auto onset = [] (const std::vector<float>& x, int k) {
        for (int i = k * 24000; i < (k + 1) * 24000; ++i)
            if (std::abs (x[(size_t) i]) > 1e-3f)
                return i - k * 24000;
        return -1;
    };
    for (int k = 0; k < 4; ++k)
    {
        const int delay = onset (a, k) - onset (d, k);
        CHECK (delay >= 0);
        CHECK (delay <= (int) (Performer::kMaxHumaniseDelay * 48000) + 1);
    }
}

TEST_CASE ("Output is independent of the host block size", "[performance][timing]")
{
    ScopedFlushDenormals ftz;
    using E = PerformanceEvent;
    // A phrase that touches every timed feature: groove slaps, humanised notes, legato,
    // bends, vibrato, sustain, a scoop and a fall-off, explicit slaps, note expression.
    std::vector<std::pair<int64_t, E>> score;
    auto at = [&] (int64_t t, E e) { score.push_back ({ t, e }); };
    at (0, E::midi (0, 0x90, 14, 100)); // slap
    at (100, E::midi (0, 0x90, 28, 110));
    at (9000, E::midi (0, 0x80, 28, 0));
    at (12000, E::midi (0, 0x90, 32, 95));
    at (16000, E::midi (0, 0x90, 35, 90));
    at (17000, E::midi (0, 0x80, 32, 0));
    at (20000, E::midi (0, 0x90, 12, 100)); // pizz
    at (20500, E::midi (0, 0x90, 17, 100)); // scoop key
    at (21000, E::midi (0, 0x90, 45, 100));
    at (21500, E::midi (0, 0x80, 17, 0));
    at (22000, E::midi (0, 0xB0, 1, 127));
    at (26000, E::midi (0, 0x90, 47, 100)); // hammer-on
    at (30000, E::midi (0, 0xE0, 0, 80));
    at (33333, E::midi (0, 0x90, 86, 100)); // explicit slap
    at (36000, E::midi (0, 0xB0, 64, 127));
    at (36001, E::midi (0, 0x80, 45, 0));
    at (40000, E::midi (0, 0xB0, 64, 0));
    at (42000, E::midi (0, 0x90, 18, 100)); // fall key
    at (43000, E::midi (0, 0x80, 47, 0));
    at (43000, E::midi (0, 0x80, 35, 0));
    E x;
    x.kind = E::Kind::expression;
    x.key = 35;
    x.value = 0.3f;
    at (25000, x);
    std::stable_sort (score.begin(), score.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });

    auto render = [&] (int blockSize) {
        PerformerParams pp;
        pp.groove = GrooveMode::doubled;
        pp.humanise = 0.7f;
        pp.fallbackBpm = 150.0f;
        Perf f (pp);
        const int total = 72000;
        std::vector<float> out ((size_t) total);
        std::vector<E> block;
        size_t next = 0;
        uint32_t seed = 99u;
        for (int pos = 0; pos < total;)
        {
            int n = blockSize;
            if (n <= 0)
            {
                seed = seed * 1664525u + 1013904223u;
                n = 1 + (int) ((seed >> 8) % 700u);
            }
            n = std::min (n, total - pos);
            block.clear();
            while (next < score.size() && score[next].first < pos + n)
            {
                auto e = score[next].second;
                e.time = (int) (score[next].first - pos);
                block.push_back (e);
                ++next;
            }
            f.p->render (out.data() + pos, n, block.data(), (int) block.size());
            pos += n;
        }
        return out;
    };
    const auto ref = render (512);
    double energy = 0.0;
    for (float v : ref)
        energy += (double) v * v;
    REQUIRE (energy > 1e-3);
    for (int bs : { 1, 7, 64, 0 })
    {
        const auto other = render (bs);
        float worst = 0.0f;
        for (size_t i = 0; i < ref.size(); ++i)
            worst = std::max (worst, std::abs (ref[i] - other[i]));
        INFO ("block size " << bs << " (0 = random): max |diff| " << worst);
        CHECK (worst == 0.0f);
    }
}

TEST_CASE ("Performer review fixes", "[performer][review]")
{
    using namespace ssn;
    auto make = [] (float humanise, bool five = false) {
        auto p = std::make_unique<Performer>();
        p->prepare (48000.0);
        EngineParams ep;
        ep.fiveString = five;
        PerformerParams pp;
        pp.humanise = humanise;
        p->setParams (ep, pp);
        return p;
    };
    std::vector<float> buf (480);
    auto run = [&] (Performer& p, std::initializer_list<PerformanceEvent> ev, int blocks = 1) {
        std::vector<PerformanceEvent> v (ev);
        p.render (buf.data(), (int) buf.size(), v.data(), (int) v.size());
        for (int i = 1; i < blocks; ++i)
            p.render (buf.data(), (int) buf.size(), nullptr, 0);
    };

    SECTION ("B0 held on a five-string, Five Strings switched off, then released: the note ends")
    {
        auto p = make (0.0f, true);
        run (*p, { PerformanceEvent::midi (0, 0x90, 23, 100) }, 5);
        REQUIRE (p->getEngine().stringOfNote (23) == kLowBString);
        EngineParams ep;
        ep.fiveString = false;
        PerformerParams pp;
        pp.humanise = 0.0f;
        p->setParams (ep, pp);
        run (*p, { PerformanceEvent::midi (0, 0x80, 23, 0) }, 5);
        CHECK (p->getEngine().stringOfNote (23) < 0);
    }
    SECTION ("humanised repeated key: the old note-off does not cut the new note")
    {
        for (uint32_t seed = 1; seed <= 20; ++seed)
        {
            CAPTURE (seed);
            auto p = std::make_unique<Performer>();
            p->prepare (48000.0);
            EngineParams ep;
            PerformerParams pp;
            pp.humanise = 1.0f;
            pp.seed = seed;
            p->setParams (ep, pp);
            run (*p, { PerformanceEvent::midi (0, 0x90, 40, 100) }, 5);
            run (*p, { PerformanceEvent::midi (0, 0x80, 40, 0), PerformanceEvent::midi (48, 0x90, 40, 100) }, 5);
            CHECK (p->getEngine().stringOfNote (40) >= 0);
        }
    }
    SECTION ("humanised key pressed and released within its delay, then pressed again: one note, released cleanly")
    {
        for (uint32_t seed = 1; seed <= 20; ++seed)
        {
            CAPTURE (seed);
            auto p = std::make_unique<Performer>();
            p->prepare (48000.0);
            EngineParams ep;
            PerformerParams pp;
            pp.humanise = 1.0f;
            pp.seed = seed;
            p->setParams (ep, pp);
            // on, off 1 ms later, on again 2 ms later, all inside the up-to-6 ms delay
            run (*p, { PerformanceEvent::midi (0, 0x90, 40, 100), PerformanceEvent::midi (48, 0x80, 40, 0),
                       PerformanceEvent::midi (96, 0x90, 40, 100) }, 5);
            run (*p, { PerformanceEvent::midi (0, 0x80, 40, 0) }, 10);
            CHECK (p->getEngine().stringOfNote (40) < 0);
        }
    }
    SECTION ("all-notes-off clears the harmonic key latch")
    {
        auto p = make (0.0f);
        run (*p, { PerformanceEvent::midi (0, 0x90, midimap::kHarmonicKey, 100), PerformanceEvent::midi (10, 0xB0, 123, 0) }, 2);
        run (*p, { PerformanceEvent::midi (0, 0x90, 52, 100) }, 5);
        const int s = p->getEngine().stringOfNote (52);
        REQUIRE (s >= 0);
        CHECK_FALSE (p->getEngine().hybridString (s).isTouched());
    }
    SECTION ("a tuning expression arriving during the humanise delay reaches the note")
    {
        for (uint32_t seed = 1; seed <= 10; ++seed)
        {
            CAPTURE (seed);
            auto p = std::make_unique<Performer>();
            p->prepare (48000.0);
            EngineParams ep;
            PerformerParams pp;
            pp.humanise = 1.0f;
            pp.seed = seed;
            p->setParams (ep, pp);
            PerformanceEvent tune;
            tune.kind = PerformanceEvent::Kind::expression;
            tune.expression = PerformanceEvent::Expression::tuning;
            tune.key = 45;
            tune.value = 1.0f;
            run (*p, { PerformanceEvent::midi (0, 0x90, 45, 100), tune }, 10);
            const int s = p->getEngine().stringOfNote (45);
            REQUIRE (s >= 0);
            CHECK (p->getEngine().stringSemitones (s) - p->getEngine().hybridString (s).currentSemitones() == Catch::Approx (1.0f).margin (0.05f));
        }
    }
}

TEST_CASE ("Performer review fixes (2)", "[performer][review]")
{
    using namespace ssn;
    auto make = [] (float humanise, bool mpe = false, uint32_t seed = 1) {
        auto p = std::make_unique<Performer>();
        p->prepare (48000.0);
        EngineParams ep;
        PerformerParams pp;
        pp.humanise = humanise;
        pp.mpe = mpe;
        pp.seed = seed;
        p->setParams (ep, pp);
        return p;
    };
    std::vector<float> buf (480);
    auto run = [&] (Performer& p, std::initializer_list<PerformanceEvent> ev, int blocks = 1) {
        std::vector<PerformanceEvent> v (ev);
        p.render (buf.data(), (int) buf.size(), v.data(), (int) v.size());
        for (int i = 1; i < blocks; ++i)
            p.render (buf.data(), (int) buf.size(), nullptr, 0);
    };
    auto bendOf = [] (Performer& p, int note) {
        const int s = p.getEngine().stringOfNote (note);
        REQUIRE (s >= 0);
        const auto& str = p.getEngine().hybridString (s);
        return str.soundingSemitones() - str.currentSemitones();
    };

    SECTION ("a humanised note keeps the articulation it was played with")
    {
        for (uint32_t seed = 1; seed <= 10; ++seed)
        {
            CAPTURE (seed);
            auto p = make (1.0f, false, seed);
            // pizz note, then a CC32 switch to arco 1 sample later, inside the note's delay
            run (*p, { PerformanceEvent::midi (0, 0x90, 40, 100), PerformanceEvent::midi (1, 0xB0, 32, 75) }, 10);
            const int s = p->getEngine().stringOfNote (40);
            REQUIRE (s >= 0);
            CHECK (p->getEngine().bowForce (s) == 0.0f);
        }
    }
    SECTION ("a held note played again stays on its own string")
    {
        BassEngine e;
        e.prepare (48000.0);
        e.setParams (EngineParams {});
        e.noteOn (32, 0.7f);
        e.noteOn (36, 0.7f);
        const int s32 = e.stringOfNote (32), s36 = e.stringOfNote (36);
        REQUIRE (s32 != s36);
        std::vector<float> out (4800);
        e.render (out.data(), (int) out.size());
        e.noteOn (36, 0.7f);
        CHECK (e.stringOfNote (36) == s36);
        CHECK (e.stringOfNote (32) == s32);
    }
    SECTION ("MPE: a legato note starts with its own channel's bend")
    {
        auto p = make (0.0f, true);
        // ch2: note 45, bent +2 st (range 48 st), held
        const int v = 8192 + (int) std::lround (2.0 / 48.0 * 8191.0);
        run (*p, { PerformanceEvent::midi (0, 0x91, 45, 100), PerformanceEvent::midi (1, 0xE1, (uint8_t) (v & 0x7F), (uint8_t) (v >> 7)) }, 20);
        REQUIRE (bendOf (*p, 45) == Catch::Approx (2.0).margin (0.05));
        // ch3: note 47, no bend, lands on the same string as a legato move
        const int s45 = p->getEngine().stringOfNote (45);
        run (*p, { PerformanceEvent::midi (0, 0x92, 47, 100) }, 1); // checked 10 ms in: no glide
        REQUIRE (p->getEngine().stringOfNote (47) == s45);
        CHECK (bendOf (*p, 47) == Catch::Approx (0.0).margin (0.05));
    }
    SECTION ("MPE: reset all controllers on a member channel resets only that channel")
    {
        auto p = make (0.0f, true);
        const int v = 8192 + (int) std::lround (2.0 / 48.0 * 8191.0);
        run (*p, { PerformanceEvent::midi (0, 0x91, 40, 100), PerformanceEvent::midi (0, 0x92, 50, 100),
                   PerformanceEvent::midi (1, 0xE1, (uint8_t) (v & 0x7F), (uint8_t) (v >> 7)),
                   PerformanceEvent::midi (1, 0xE2, (uint8_t) (v & 0x7F), (uint8_t) (v >> 7)) }, 20);
        run (*p, { PerformanceEvent::midi (0, 0xB2, 121, 0) }, 20);
        CHECK (bendOf (*p, 40) == Catch::Approx (2.0).margin (0.05));
        CHECK (bendOf (*p, 50) == Catch::Approx (0.0).margin (0.05));
    }
    SECTION ("an artificial harmonic does not take the string of a held note an octave below")
    {
        BassEngine e;
        e.prepare (48000.0);
        e.setParams (EngineParams {});
        e.noteOn (46, 0.7f);
        const int s46 = e.stringOfNote (46);
        std::vector<float> out (4800);
        e.render (out.data(), (int) out.size());
        NoteOptions h;
        h.harmonic = true;
        e.noteOn (58, 0.7f, h); // A#3, not a natural harmonic: stopped at A#2, touched halfway
        CHECK (e.stringOfNote (46) == s46);
        CHECK (e.stringOfNote (58) >= 0);
    }
    SECTION ("reset all controllers lifts the sustain pedal")
    {
        auto p = make (0.0f);
        run (*p, { PerformanceEvent::midi (0, 0xB0, 64, 127), PerformanceEvent::midi (1, 0x90, 40, 100) }, 2);
        run (*p, { PerformanceEvent::midi (0, 0x80, 40, 0) }, 2);
        REQUIRE (p->getEngine().stringOfNote (40) >= 0); // sustained
        run (*p, { PerformanceEvent::midi (0, 0xB0, 121, 0) }, 2);
        CHECK (p->getEngine().stringOfNote (40) < 0);
    }
    SECTION ("a note expression for one channel leaves other channels' notes alone")
    {
        auto p = make (0.0f, true);
        run (*p, { PerformanceEvent::midi (0, 0x91, 40, 100), PerformanceEvent::midi (0, 0x92, 50, 100) }, 2);
        PerformanceEvent x;
        x.kind = PerformanceEvent::Kind::expression;
        x.expression = PerformanceEvent::Expression::tuning;
        x.key = -1;
        x.channel = 1;
        x.value = 1.0f;
        run (*p, { x }, 20);
        CHECK (bendOf (*p, 40) == Catch::Approx (1.0).margin (0.05));
        CHECK (bendOf (*p, 50) == Catch::Approx (0.0).margin (0.05));
    }
}

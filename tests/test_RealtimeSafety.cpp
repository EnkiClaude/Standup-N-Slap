// SPDX-License-Identifier: AGPL-3.0-only
// Counts heap allocations made while the audio-thread API runs.
#include <catch2/catch_test_macros.hpp>

#include "ssn/BassEngine.h"
#include "ssn/Performer.h"

#include <atomic>
#include <cstdlib>
#include <new>
#include <vector>

namespace
{
std::atomic<bool> counting { false };
std::atomic<int> allocations { 0 };
} // namespace

void* operator new (std::size_t n)
{
    if (counting.load (std::memory_order_relaxed))
        allocations.fetch_add (1, std::memory_order_relaxed);
    if (void* p = std::malloc (n == 0 ? 1 : n))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

TEST_CASE ("Audio-thread engine calls never allocate", "[engine][realtime]")
{
    auto engine = std::make_unique<ssn::BassEngine>();
    engine->prepare (48000.0);
    std::vector<float> buf (256);

    allocations = 0;
    counting = true;
    for (int mode = 0; mode < 2; ++mode)
    {
        ssn::EngineParams p;
        p.mode = (ssn::EngineMode) mode;
        for (int mat = 0; mat < 3; ++mat)
        {
            p.material = (ssn::MaterialId) mat;
            p.exciter.pluckAngle = 0.3f * (float) mat + 0.1f;
            p.articulation = (ssn::Articulation) ((mat + mode) % 4);
            // Every pickup on, EQ and compression active: their coefficient updates must not allocate.
            p.pickups = { 1.0f, 1.0f, 1.0f, 1.0f, (ssn::PiezoType) mat };
            p.preamp = { 3.0f * (float) mat, -2.0f, 300.0f + 400.0f * (float) mat, 4.0f, 0.5f * (float) mat };
            p.floorDb = 2.0f * (float) mat;
            p.sympathetic = 0.5f + (float) mat;
            p.lowExtension = mat == 1;
            p.fiveString = mat == 2;
            p.ricochetBounces = mat == 1 ? 4 : 0;
            engine->setParams (p);
            for (int note : { 25, 28, 30, 33, 40, 45, 52 })
            {
                engine->noteOn (note, 0.9f);
                engine->render (buf.data(), (int) buf.size());
            }
            for (int i = 0; i < 80; ++i) // long enough for the grid→modal hand-off
                engine->render (buf.data(), (int) buf.size());
            engine->noteOn (86, 0.8f); // hand slap (fingers)
            for (int k = ssn::midimap::kKnockFirst; k <= ssn::midimap::kKnockLast; ++k)
                engine->noteOn (k, 0.7f); // body knocks
            engine->noteOn (14, 1.0f); // keyswitch: slap
            engine->render (buf.data(), (int) buf.size());
            engine->noteOn (31, 0.7f); // on the E string (30 still held)
            engine->render (buf.data(), (int) buf.size());
            for (int note : { 25, 28, 30, 31, 33, 40, 45, 52 })
                engine->noteOff (note);
            engine->render (buf.data(), (int) buf.size());

            // Arco: strokes, a slur, a bow change, expression and the bow lifting.
            engine->noteOn (ssn::midimap::kArcoKey, 1.0f);
            engine->setBowExpression (0.5f);
            for (int note : { 28, 38, 45 })
            {
                engine->noteOn (note, 0.7f);
                engine->render (buf.data(), (int) buf.size());
            }
            engine->noteOn (47, 0.7f); // slur on the G string
            for (int i = 0; i < 20; ++i)
                engine->render (buf.data(), (int) buf.size());
            engine->noteOff (28);
            engine->noteOn (28, 0.9f); // bow change
            engine->setBowExpression (1.0f);
            engine->render (buf.data(), (int) buf.size());
            for (int note : { 28, 38, 45, 47 })
                engine->noteOff (note);
            for (int i = 0; i < 10; ++i)
                engine->render (buf.data(), (int) buf.size());
            engine->noteOn (ssn::midimap::kKeyswitchFirst, 1.0f); // back to pizz

            // Harmonics: natural and artificial, plucked and bowed, the touch lifting.
            ssn::NoteOptions harm;
            harm.harmonic = true;
            for (int note : { 40, 52, 41 })
            {
                engine->noteOn (note, 0.8f, harm);
                engine->render (buf.data(), (int) buf.size());
            }
            for (int i = 0; i < 40; ++i) // past the touch hold
                engine->render (buf.data(), (int) buf.size());
            // Spiccato, tremolo (with a slur) and col legno.
            for (int ks = ssn::midimap::kSpiccatoKey; ks <= ssn::midimap::kColLegnoKey; ++ks)
            {
                engine->noteOn (ks, 1.0f);
                engine->noteOn (33, 0.8f);
                engine->noteOn (45, 0.6f);
                for (int i = 0; i < 15; ++i)
                    engine->render (buf.data(), (int) buf.size());
                engine->noteOn (47, 0.6f);
                engine->render (buf.data(), (int) buf.size());
                for (int note : { 33, 45, 47 })
                    engine->noteOff (note);
                engine->render (buf.data(), (int) buf.size());
            }
            engine->noteOn (ssn::midimap::kArcoKey, 1.0f);
            engine->noteOn (47, 0.8f, harm);
            engine->render (buf.data(), (int) buf.size());
            engine->noteOn (31, 0.8f); // an ordinary note lifts the touch on the E string
            engine->render (buf.data(), (int) buf.size());
            for (int note : { 31, 40, 41, 47, 52 })
                engine->noteOff (note);
            engine->render (buf.data(), (int) buf.size());
            engine->noteOn (ssn::midimap::kKeyswitchFirst, 1.0f);
        }
    }
    engine->allNotesOff();
    engine->render (buf.data(), (int) buf.size());
    counting = false;
    CHECK (allocations.load() == 0);
}

TEST_CASE ("Audio-thread performer calls never allocate", "[performer][realtime]")
{
    using ssn::PerformanceEvent;
    auto perf = std::make_unique<ssn::Performer>();
    perf->prepare (48000.0);
    std::vector<float> buf (512), micStem (512), piezoStem (512), magStem (512), fbStem (512);
    const ssn::StemOutputs stems { micStem.data(), piezoStem.data(), magStem.data(), fbStem.data() };
    std::vector<PerformanceEvent> ev;
    ev.reserve (64);

    allocations = 0;
    counting = true;
    for (int groove = 0; groove < (int) ssn::GrooveMode::count; ++groove)
    {
        ssn::EngineParams ep;
        ssn::PerformerParams pp;
        ep.allocation = (ssn::AllocationPolicy) (groove % 3);
        ep.legatoStyle = (ssn::LegatoStyle) (groove % 3);
        pp.groove = (ssn::GrooveMode) groove;
        pp.humanise = 0.2f * (float) groove;
        pp.mpe = groove % 2 == 1;
        perf->setParams (ep, pp);
        ssn::Transport tr;
        tr.valid = groove > 1;
        tr.bpm = 140.0;
        perf->setTransport (tr);
        ev.clear();
        ev.push_back (PerformanceEvent::midi (0, 0xB0, 1, 90));            // mod wheel
        ev.push_back (PerformanceEvent::midi (10, 0x91, 17, 100));         // scoop key
        ev.push_back (PerformanceEvent::midi (20, 0x91, 33, 100));
        ev.push_back (PerformanceEvent::midi (30, 0xE1, 0, 70));           // bend
        ev.push_back (PerformanceEvent::midi (40, 0xB0, 20, 2));           // string select
        ev.push_back (PerformanceEvent::midi (50, 0x92, 40, 90));
        ev.push_back (PerformanceEvent::midi (60, 0xD2, 100));             // pressure
        ev.push_back (PerformanceEvent::midi (70, 0xB0, 64, 127));         // sustain
        ev.push_back (PerformanceEvent::midi (80, 0x81, 33, 0));
        ev.push_back (PerformanceEvent::midi (90, 0x90, 35, 80));          // legato on A
        ev.push_back (PerformanceEvent::midi (100, 0xC0, 2));              // program: slap
        ev.push_back (PerformanceEvent::midi (110, 0xB0, 32, 100));        // CC32 articulation
        PerformanceEvent x;
        x.time = 120;
        x.kind = PerformanceEvent::Kind::expression;
        x.key = 40;
        x.value = 0.5f;
        ev.push_back (x);
        ev.push_back (PerformanceEvent::midi (200, 0x90, 84, 90));         // explicit hand slap
        ev.push_back (PerformanceEvent::midi (300, 0xB0, 64, 0));
        ev.push_back (PerformanceEvent::midi (400, 0x91, 18, 100));        // fall key
        ev.push_back (PerformanceEvent::midi (410, 0x92, 40, 0));
        ev.push_back (PerformanceEvent::midi (420, 0x80, 35, 0));
        perf->render (buf.data(), (int) buf.size(), ev.data(), (int) ev.size(), stems);
        for (int i = 0; i < 60; ++i)
            perf->render (buf.data(), (int) buf.size(), nullptr, 0);
    }
    PerformanceEvent off = PerformanceEvent::midi (0, 0xB0, 123, 0);
    perf->render (buf.data(), (int) buf.size(), &off, 1);
    counting = false;
    CHECK (allocations.load() == 0);
}

TEST_CASE ("The allocation counter itself works", "[realtime]")
{
    allocations = 0;
    counting = true;
    // Escapes through a volatile pointer: otherwise the compiler may elide new/delete.
    static int* volatile escape = nullptr;
    escape = new int (1);
    counting = false;
    delete escape;
    CHECK (allocations.load() == 1);
}

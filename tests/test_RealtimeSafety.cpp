// SPDX-License-Identifier: AGPL-3.0-only
// Counts heap allocations made while the audio-thread API runs.
#include <catch2/catch_test_macros.hpp>

#include "ssn/BassEngine.h"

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
            engine->setParams (p);
            for (int note : { 28, 30, 33, 40, 45, 52 })
            {
                engine->noteOn (note, 0.9f);
                engine->render (buf.data(), (int) buf.size());
            }
            for (int i = 0; i < 80; ++i) // long enough for the grid→modal hand-off
                engine->render (buf.data(), (int) buf.size());
            engine->noteOn (86, 0.8f); // hand slap (fingers)
            engine->noteOn (14, 1.0f); // keyswitch: slap
            engine->render (buf.data(), (int) buf.size());
            engine->noteOn (31, 0.7f); // on the E string (30 still held)
            engine->render (buf.data(), (int) buf.size());
            for (int note : { 28, 30, 31, 33, 40, 45, 52 })
                engine->noteOff (note);
            engine->render (buf.data(), (int) buf.size());
        }
    }
    engine->allNotesOff();
    engine->render (buf.data(), (int) buf.size());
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

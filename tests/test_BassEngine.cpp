// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>

#include "TestUtils.h"
#include "ssn/BassEngine.h"

#include <cmath>
#include <memory>
#include <vector>

using namespace ssn;

TEST_CASE ("Engine is silent when idle and sounds after a note", "[engine]")
{
    BassEngine e;
    e.prepare (48000.0);
    std::vector<float> buf (512);

    e.render (buf.data(), (int) buf.size());
    for (float v : buf)
        REQUIRE (v == 0.0f);

    e.noteOn (33, 0.8f);
    e.render (buf.data(), (int) buf.size());
    float peak = 0.0f;
    for (float v : buf)
    {
        REQUIRE (std::isfinite (v));
        peak = std::max (peak, std::abs (v));
    }
    CHECK (peak > 0.01f);
}

TEST_CASE ("Notes on the same string are monophonic; other strings ring on", "[engine]")
{
    BassEngine e;
    e.prepare (48000.0);

    e.noteOn (28, 0.7f); // E1, E string
    e.noteOn (30, 0.7f); // F#1, also E string
    CHECK (e.heldNoteOnString (0) == 30);

    e.noteOn (33, 0.7f); // A string
    CHECK (e.heldNoteOnString (1) == 33);
    CHECK (e.heldNoteOnString (0) == 30);

    e.noteOff (28); // stale note-off must not damp the re-stopped string
    CHECK (e.heldNoteOnString (0) == 30);
}

TEST_CASE ("All-notes-off silences the instrument", "[engine]")
{
    BassEngine e;
    e.prepare (44100.0);
    for (int n : { 28, 35, 40, 50 })
        e.noteOn (n, 1.0f);

    std::vector<float> buf (44100);
    e.render (buf.data(), 2000);
    e.allNotesOff();
    e.render (buf.data(), (int) buf.size());

    for (int s = 0; s < kNumStrings; ++s)
        CHECK_FALSE (e.isStringActive (s));
}

TEST_CASE ("Low-C extension: C1 to D#1 on the E string, only when switched on", "[engine][extension]")
{
    constexpr double fs = 48000.0;
    for (int mode = 0; mode < 2; ++mode)
    {
        CAPTURE (mode);
        auto e = std::make_unique<ssn::BassEngine>();
        e->prepare (fs);
        ssn::EngineParams p;
        p.mode = (ssn::EngineMode) mode;
        e->setParams (p);
        e->noteOn (24, 0.8f);
        CHECK (e->stringOfNote (24) == -1); // no extension: C1 is out of range
        p.lowExtension = true;
        e->setParams (p);
        for (int note : { 24, 26, 27 })
        {
            CAPTURE (note);
            e->noteOn (note, 0.8f);
            REQUIRE (e->stringOfNote (note) == 0);
            std::vector<float> out ((size_t) (1.2 * fs)), drive (out.size());
            for (size_t i = 0; i < out.size(); ++i)
            {
                e->render (&out[i], 1);
                drive[i] = mode == 1 ? e->hybridString (0).bridgeDrive() : out[i];
            }
            const double f = ssn::midiToHz (note, 440.0);
            const double period = ssn::test::estimatePeriod (drive, 24000, 9600, fs / f);
            CHECK (std::abs (1200.0 * std::log2 ((fs / period) / f)) < 8.0);
            e->noteOff (note);
        }
        // B0 is still out of range, and notes from E1 up use the strings as before.
        e->noteOn (23, 0.8f);
        CHECK (e->stringOfNote (23) == -1);
        e->noteOn (33, 0.8f);
        CHECK (e->stringOfNote (33) == 1);
        e->noteOff (33);
    }
    // No slide across the nut: from C1 to G1 (overlapping) the E string is re-stopped, not glided.
    auto e = std::make_unique<ssn::BassEngine>();
    e->prepare (fs);
    ssn::EngineParams p;
    p.lowExtension = true;
    p.legatoStyle = ssn::LegatoStyle::slide;
    p.chordWindow = 0.0f;
    e->setParams (p);
    std::vector<float> out (4800);
    e->noteOn (24, 0.8f);
    e->render (out.data(), (int) out.size());
    e->noteOn (31, 0.8f, ssn::NoteOptions { 0 });
    CHECK (e->hybridString (0).currentSemitones() == 3.0f);
    CHECK_FALSE (e->hybridString (0).isSliding());
}

TEST_CASE ("Body knocks: F6 to G6 knock on the body, no string is played", "[engine][knock]")
{
    constexpr double fs = 48000.0;
    auto render = [] (int note, float velocity, ssn::EngineMode mode) {
        auto e = std::make_unique<ssn::BassEngine>();
        e->prepare (fs);
        ssn::EngineParams p;
        p.mode = mode;
        e->setParams (p);
        e->noteOn (note, velocity);
        if (note >= ssn::midimap::kKnockFirst)
            CHECK (e->stringOfNote (note) == -1); // percussion: no string holds it
        std::vector<float> out ((size_t) (0.5 * fs));
        e->render (out.data(), (int) out.size());
        double s = 0.0;
        for (size_t i = 0; i < 2400; ++i)
            s += (double) out[i] * out[i];
        return 10.0 * std::log10 (s / 2400.0 + 1e-30);
    };
    const double pizz = render (40, 0.8f, ssn::EngineMode::standard);
    for (int note = ssn::midimap::kKnockFirst; note <= ssn::midimap::kKnockLast; ++note)
    {
        CAPTURE (note);
        const double loud = render (note, 0.8f, ssn::EngineMode::standard);
        CHECK (loud < pizz + 1.0);
        CHECK (loud > pizz - 20.0);
        CHECK (render (note, 0.2f, ssn::EngineMode::standard) < loud - 3.0);
        CHECK (render (note, 0.8f, ssn::EngineMode::eco) < -120.0); // Standard engine only
    }
}

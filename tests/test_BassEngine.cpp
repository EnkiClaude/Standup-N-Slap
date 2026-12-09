// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>

#include "ssn/BassEngine.h"

#include <cmath>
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

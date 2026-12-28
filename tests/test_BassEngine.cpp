// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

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

TEST_CASE ("Five strings: a low B below the E, only when fitted", "[engine][fivestring]")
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
        e->noteOn (23, 0.8f);
        CHECK (e->stringOfNote (23) == -1); // four strings: B0 is out of range
        p.fiveString = true;
        p.lowExtension = true; // ignored with five strings: the B string plays C1
        e->setParams (p);
        for (int note : { 23, 24, 27 })
        {
            CAPTURE (note);
            e->noteOn (note, 0.8f);
            REQUIRE (e->stringOfNote (note) == ssn::kLowBString);
            std::vector<float> out ((size_t) (1.2 * fs)), drive (out.size());
            for (size_t i = 0; i < out.size(); ++i)
            {
                e->render (&out[i], 1);
                drive[i] = mode == 1 ? e->hybridString (ssn::kLowBString).bridgeDrive() : out[i];
            }
            const double f = ssn::midiToHz (note, 440.0);
            const double period = ssn::test::estimatePeriod (drive, 24000, 9600, fs / f);
            CHECK (std::abs (1200.0 * std::log2 ((fs / period) / f)) < 8.0);
            e->noteOff (note);
        }
        // The usual strings keep their notes: E1 on the E string, A1 on the A string.
        e->noteOn (28, 0.8f);
        CHECK (e->stringOfNote (28) == 0);
        e->noteOn (33, 0.8f);
        CHECK (e->stringOfNote (33) == 1);
        e->allNotesOff();
        // A forced string (CC20 = 5, MIDI channel 5) puts a note within reach on the B string.
        ssn::NoteOptions o;
        o.forcedString = ssn::kLowBString;
        e->noteOn (30, 0.8f, o);
        CHECK (e->stringOfNote (30) == ssn::kLowBString);
        e->allNotesOff();
        // B0 is a note here, so col legno has moved to B-1 (which works on four strings too).
        e->noteOn (ssn::midimap::kColLegnoAltKey, 1.0f);
        CHECK (e->currentArticulation() == ssn::Articulation::colLegno);
        e->noteOn (ssn::midimap::kKeyswitchFirst, 1.0f);
        CHECK (e->currentArticulation() == ssn::Articulation::pizz);
    }
}

TEST_CASE ("Five strings: the B rings sympathetically only when fitted", "[engine][fivestring]")
{
    constexpr double fs = 48000.0;
    // B0's second partial is B1 (MIDI 35): play B1 on the A string and listen to the B
    // string's sympathetic answer in the output after a damped note-off.
    auto tail = [] (bool five) {
        auto e = std::make_unique<ssn::BassEngine>();
        e->prepare (fs);
        ssn::EngineParams p;
        p.fiveString = five;
        p.sympathetic = 1.0f;
        e->setParams (p);
        e->noteOn (35, 0.9f);
        std::vector<float> out ((size_t) (2.0 * fs));
        e->render (out.data(), (int) fs);
        e->noteOff (35);
        e->render (out.data() + (size_t) fs, (int) fs);
        return ssn::test::toneAmplitude (out, (size_t) (1.4 * fs), (size_t) (0.4 * fs), ssn::midiToHz (23, 440.0), fs);
    };
    CHECK (ssn::test::toDb (tail (true)) > ssn::test::toDb (tail (false)) + 6.0);
}

TEST_CASE ("Five Strings switched off before a rest stroke lands", "[engine][fivestring]")
{
    // An E-string pizz with five strings schedules a rest stroke onto the low B; switching
    // the B off before it lands must not touch a string that is no longer there.
    auto e = std::make_unique<ssn::BassEngine>();
    e->prepare (48000.0);
    ssn::EngineParams p;
    p.fiveString = true;
    p.followThrough = 1.0f;
    e->setParams (p);
    e->noteOn (28, 1.0f);
    REQUIRE (e->stringOfNote (28) == 0);
    p.fiveString = false;
    e->setParams (p);
    std::vector<float> out (9600);
    e->render (out.data(), (int) out.size());
    for (float x : out)
        REQUIRE (std::isfinite (x));
    CHECK_FALSE (e->isStringActive (ssn::kLowBString));
}

TEST_CASE ("Four strings: nothing excites the absent low B", "[engine][fivestring]")
{
    // Hand slaps, body knocks, every technique, rest strokes from the E, a harmonic and a
    // forced string 5: the B string must stay silent when it is not fitted.
    auto e = std::make_unique<ssn::BassEngine>();
    e->prepare (48000.0);
    ssn::EngineParams p;
    p.sympathetic = 1.0f;
    e->setParams (p);
    std::vector<float> buf (512);
    bool everActive = false;
    auto play = [&] {
        for (int i = 0; i < 40; ++i)
        {
            e->render (buf.data(), (int) buf.size());
            everActive = everActive || e->isStringActive (ssn::kLowBString);
        }
    };
    for (int key = ssn::midimap::kHandSlapFirst; key <= ssn::midimap::kKnockLast; ++key)
    {
        e->noteOn (key, 1.0f);
        play();
    }
    for (int ks : { 12, 13, 14, 15, 16, 19, 21, 22, 23 })
    {
        e->noteOn (ks, 1.0f);
        e->noteOn (28, 0.9f);
        play();
        e->noteOff (28);
    }
    ssn::NoteOptions o;
    o.forcedString = ssn::kLowBString;
    e->noteOn (30, 0.9f, o);
    o = {};
    o.harmonic = true;
    e->noteOn (35, 0.9f, o);
    play();
    CHECK_FALSE (everActive);
}

TEST_CASE ("String Age: old strings lose their highs and sustain, not their attack", "[engine][age]")
{
    constexpr double fs = 48000.0;
    struct Measure { double attack, fundLate, highLate; };
    auto measure = [] (ssn::EngineMode mode, float age) {
        auto e = std::make_unique<ssn::BassEngine>();
        e->prepare (fs);
        ssn::EngineParams p;
        p.mode = mode;
        p.stringAge = age;
        e->setParams (p);
        e->noteOn (33, 0.8f);
        std::vector<float> out ((size_t) (2.0 * fs));
        e->render (out.data(), (int) out.size());
        double a = 0.0;
        for (size_t i = 0; i < 960; ++i)
            a += (double) out[i] * out[i];
        const double f = ssn::midiToHz (33, 440.0);
        // Partial 12 where it really is: the Standard string is stiff (B = 1.2e-4 on the A).
        const double partial12 = 12.0 * f * (mode == ssn::EngineMode::standard ? std::sqrt (1.0 + 1.2e-4 * 143.0) : 1.0);
        return Measure { 10.0 * std::log10 (a / 960.0),
                         ssn::test::toDb (ssn::test::toneAmplitude (out, (size_t) (1.5 * fs), 4800, f, fs)),
                         ssn::test::toDb (ssn::test::toneAmplitude (out, (size_t) (0.6 * fs), 4800, partial12, fs)) };
    };
    for (int mode = 0; mode < 2; ++mode)
    {
        CAPTURE (mode);
        const auto fresh = measure ((ssn::EngineMode) mode, 0.0f);
        const auto old = measure ((ssn::EngineMode) mode, 1.0f);
        CHECK (std::abs (old.attack - fresh.attack) < 1.0);
        CHECK (old.fundLate < fresh.fundLate - 4.0); // shorter sustain
        CHECK (old.highLate < fresh.highLate - 4.0); // the highs die first
    }
}

TEST_CASE ("Review fixes: re-prepare, slides, overlapping techniques, falls", "[engine][review]")
{
    using namespace ssn;
    SECTION ("a second prepare at another rate matches a fresh engine (sympathetic modes)")
    {
        auto a = std::make_unique<BassEngine>();
        auto b = std::make_unique<BassEngine>();
        a->prepare (44100.0);
        a->prepare (96000.0);
        b->prepare (96000.0);
        std::vector<float> ya (9600), yb (9600);
        a->noteOn (45, 0.8f);
        b->noteOn (45, 0.8f);
        a->render (ya.data(), (int) ya.size());
        b->render (yb.data(), (int) yb.size());
        double diff = 0.0, ref = 0.0;
        for (size_t i = 0; i < ya.size(); ++i)
        {
            diff += std::abs (ya[i] - yb[i]);
            ref += std::abs (yb[i]);
        }
        CHECK (diff < 1.0e-3 * ref);
    }
    SECTION ("a string setting changed during a slide: the slide still reaches its note")
    {
        auto e = std::make_unique<BassEngine>();
        e->prepare (48000.0);
        EngineParams p;
        p.legatoStyle = LegatoStyle::slide;
        p.glideTime = 0.08f;
        e->setParams (p);
        NoteOptions on;
        on.forcedString = 3;
        e->noteOn (45, 0.8f, on);           // A2 on the G string (+2)
        std::vector<float> out (4800);
        e->render (out.data(), (int) out.size());
        e->noteOn (50, 0.8f, on);           // D3 (+7), overlapping: a slide
        e->render (out.data(), 960);        // 20 ms into the slide
        p.stringAge = 0.4f;                 // automation during the slide
        e->setParams (p);
        e->render (out.data(), (int) out.size());
        CHECK (e->hybridString (3).currentSemitones() == Catch::Approx (7.0f).margin (0.01f));
    }
    SECTION ("a pizz on a string the bow is drawing stops the bow, even overlapping")
    {
        auto e = std::make_unique<BassEngine>();
        e->prepare (48000.0);
        EngineParams p;
        p.articulation = Articulation::arco;
        e->setParams (p);
        NoteOptions on;
        on.forcedString = 1;
        e->noteOn (35, 0.7f, on);
        std::vector<float> out (24000);
        e->render (out.data(), (int) out.size());
        REQUIRE (e->isStringBowed (1));
        NoteOptions pizz = on;
        pizz.articulation = (int) Articulation::pizz;
        e->noteOn (37, 0.7f, pizz); // overlapping, 2 semitones up
        e->render (out.data(), 4800);
        CHECK_FALSE (e->isStringBowed (1));
    }
    SECTION ("tremolo slurred into an arco note sustains (no more bow changes)")
    {
        auto e = std::make_unique<BassEngine>();
        e->prepare (48000.0);
        EngineParams p;
        e->setParams (p);
        NoteOptions trem, arco;
        trem.forcedString = arco.forcedString = 2;
        trem.articulation = (int) Articulation::tremolo;
        arco.articulation = (int) Articulation::arco;
        e->noteOn (40, 0.7f, trem);
        std::vector<float> out (12000);
        e->render (out.data(), (int) out.size());
        e->noteOn (42, 0.7f, arco); // overlapping
        int flips = 0;
        float last = 0.0f, y = 0.0f;
        for (int i = 0; i < 24000; ++i)
        {
            e->render (&y, 1);
            const float v = e->bowSpeed (2);
            if (i > 14400 && v * last < 0.0f) // after the new stroke's own direction change
                ++flips;
            if (v != 0.0f)
                last = v;
        }
        CHECK (flips == 0);
    }
    SECTION ("no fall below an open string")
    {
        auto e = std::make_unique<BassEngine>();
        e->prepare (48000.0);
        EngineParams p;
        p.fallSemitones = 5.0f;
        e->setParams (p);
        e->noteOn (33, 0.8f); // open A
        const int s = e->stringOfNote (33);
        std::vector<float> out (4800);
        e->render (out.data(), (int) out.size());
        e->noteOff (33, true);
        float lowest = 0.0f, y = 0.0f;
        for (int i = 0; i < 24000; ++i)
        {
            e->render (&y, 1);
            lowest = std::min (lowest, e->stringSemitones (s));
        }
        CHECK (lowest > -0.5f);
    }
}

TEST_CASE ("Engine review fixes (2): double stops, slaps before plucks, harmonics", "[engine][review]")
{
    const double fs = 48000.0;
    auto peakOf = [] (BassEngine& e, double seconds, double fsr) {
        std::vector<float> out ((size_t) (seconds * fsr));
        e.render (out.data(), (int) out.size());
        float m = 0.0f;
        for (float v : out)
            m = std::max (m, std::abs (v));
        return m;
    };
    SECTION ("a bowed double stop is one stroke: both strings move the same way")
    {
        auto e = std::make_unique<BassEngine>();
        e->prepare (fs);
        EngineParams p;
        p.articulation = Articulation::arco;
        e->setParams (p);
        for (int stroke = 0; stroke < 3; ++stroke)
        {
            e->noteOn (28, 0.6f);
            e->noteOn (33, 0.6f);
            peakOf (*e, 0.3, fs);
            const int a = e->stringOfNote (28), b = e->stringOfNote (33);
            CAPTURE (stroke);
            CHECK (e->bowSpeed (a) * e->bowSpeed (b) > 0.0f);
            e->noteOff (28);
            e->noteOff (33);
            peakOf (*e, 0.2, fs);
        }
    }
    SECTION ("a string bowed again within the chord window is a new stroke")
    {
        auto e = std::make_unique<BassEngine>();
        e->prepare (fs);
        EngineParams p;
        p.articulation = Articulation::arco;
        e->setParams (p);
        NoteOptions a, b;
        a.forcedString = 1;
        b.forcedString = 2;
        e->noteOn (33, 0.6f, a);
        peakOf (*e, 0.010, fs);
        e->noteOn (38, 0.6f, b); // a double stop with the first
        peakOf (*e, 0.010, fs);
        e->noteOff (33);
        e->noteOn (35, 0.6f, a); // string 1 again: the bow changes direction
        peakOf (*e, 0.3, fs);
        CHECK (e->bowSpeed (1) * e->bowSpeed (2) < 0.0f);
    }
    SECTION ("a note plucked just after a hand slap is not muted by it")
    {
        auto pluck = [&] (bool slap) {
            auto e = std::make_unique<BassEngine>();
            e->prepare (fs);
            e->setParams (EngineParams {});
            if (slap)
            {
                e->handSlap (HandPart::palm, 0.8f);
                peakOf (*e, 0.005, fs);
            }
            e->noteOn (45, 0.8f);
            const int str = e->stringOfNote (45);
            peakOf (*e, 0.3, fs);
            // The plucked string's own drive 0.3–0.4 s after the pluck (the others are muted
            // by the slap, so the mix would differ anyway).
            float m = 0.0f, y;
            for (int i = 0; i < (int) (0.1 * fs); ++i)
            {
                e->render (&y, 1);
                m = std::max (m, std::abs (e->hybridString (str).bridgeDrive()));
            }
            return m;
        };
        CHECK (pluck (true) > 0.5f * pluck (false));
    }
    SECTION ("a note after a harmonic held past its touch is a fresh pluck, not a pull-off")
    {
        auto run = [&] (bool afterHarmonic) {
            auto e = std::make_unique<BassEngine>();
            e->prepare (fs);
            EngineParams p;
            p.legatoStyle = LegatoStyle::hammer;
            e->setParams (p);
            if (afterHarmonic)
            {
                NoteOptions h;
                h.harmonic = true;
                h.forcedString = 0;
                e->noteOn (40, 0.8f, h);
                peakOf (*e, 0.5, fs); // the touch lifts after 0.3 s
                REQUIRE_FALSE (e->isStringTouched (0));
            }
            NoteOptions o;
            o.forcedString = 0;
            e->noteOn (38, 0.8f, o);
            return peakOf (*e, 0.05, fs);
        };
        CHECK (run (true) > 0.7f * run (false));
    }
}

TEST_CASE ("Soft notes are darker than hard ones, in both engines at the same level", "[engine][velocity]")
{
    constexpr double fs = 48000.0;
    auto play = [] (ssn::EngineMode mode, ssn::Articulation art, float velocity) {
        auto e = std::make_unique<ssn::BassEngine>();
        e->prepare (fs);
        ssn::EngineParams p;
        p.mode = mode;
        p.articulation = art;
        e->setParams (p);
        e->noteOn (33, velocity);
        std::vector<float> out ((size_t) (0.5 * fs));
        e->render (out.data(), (int) out.size());
        return out;
    };
    // Partials 10-20 (0.55-1.1 kHz) against the first four, over the first 150 ms.
    auto tilt = [] (const std::vector<float>& x, bool stiff) {
        double lo = 0.0, hi = 0.0;
        for (int m = 1; m <= 20; ++m)
        {
            const double f = m * ssn::midiToHz (33, 440.0) * (stiff ? std::sqrt (1.0 + 1.2e-4 * (m * m - 1)) : 1.0);
            const double a = ssn::test::toneAmplitude (x, 480, 7200, f, fs);
            if (m <= 4)
                lo += a * a;
            else if (m >= 10)
                hi += a * a;
        }
        return 10.0 * std::log10 (hi / lo);
    };
    auto rmsDb = [] (const std::vector<float>& x) {
        double e = 0.0;
        for (float v : x)
            e += (double) v * v;
        return 10.0 * std::log10 (e / (double) x.size());
    };
    double level[2] {};
    for (int m = 0; m < 2; ++m)
    {
        CAPTURE (m);
        const auto mode = (ssn::EngineMode) m;
        const bool stiff = mode == ssn::EngineMode::standard;
        const auto soft = play (mode, ssn::Articulation::pizz, 0.35f), hard = play (mode, ssn::Articulation::pizz, 0.85f);
        INFO ("tilt soft " << tilt (soft, stiff) << " dB, hard " << tilt (hard, stiff) << " dB");
        CHECK (tilt (hard, stiff) - tilt (soft, stiff) > 3.5); // the old, flatter velocity curve gave 1.3
        level[m] = rmsDb (hard);
    }
    INFO ("levels " << level[0] << ", " << level[1] << " dB");
    CHECK (std::abs (level[0] - level[1]) < 4.0); // switching engines keeps the level (was 17 dB)
}

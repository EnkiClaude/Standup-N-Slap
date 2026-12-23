// SPDX-License-Identifier: AGPL-3.0-only
// Harmonics (docs/design/harmonics.md): a light left-hand touch at a node damps every mode
// that moves there. Natural harmonics of the open strings, artificial ones an octave above a
// stopped note, plucked and bowed; the G#0 key and the Harmonics parameter.
#include <catch2/catch_test_macros.hpp>

#include "TestUtils.h"
#include "ssn/BassEngine.h"
#include "ssn/ModalString.h"
#include "ssn/Performer.h"

#include <cmath>
#include <memory>
#include <vector>

using namespace ssn;

namespace
{
constexpr double kFs = 48000.0;

struct Take
{
    int string = -1;
    std::vector<float> drive; ///< bridge drive of the sounding string
};

Take play (int note, bool harmonic, bool arco = false, double seconds = 2.0)
{
    auto e = std::make_unique<BassEngine>();
    e->prepare (kFs);
    EngineParams p;
    p.harmonics = harmonic;
    if (arco)
        p.articulation = Articulation::arco;
    e->setParams (p);
    e->noteOn (note, 0.8f);
    Take t;
    t.string = e->stringOfNote (note);
    t.drive.resize ((size_t) (seconds * kFs));
    float out = 0.0f;
    for (auto& d : t.drive)
    {
        e->render (&out, 1);
        d = e->hybridString (t.string).bridgeDrive();
    }
    return t;
}

double centsOff (const std::vector<float>& x, double f)
{
    const double period = test::estimatePeriod (x, 40000, 9600, kFs / f);
    return 1200.0 * std::log2 ((kFs / period) / f);
}
} // namespace

TEST_CASE ("Touch damping: modes with a node under the finger survive", "[harmonics]")
{
    StringSetup s;
    s.stringIndex = 0;
    s.material = &getMaterial (MaterialId::steel);
    ModalString m;
    m.prepare (kFs);
    m.configure (s);
    const float L = s.length();
    const float t1 = m.getModeT60 (0), t2 = m.getModeT60 (1), t4 = m.getModeT60 (3);
    m.setTouch (0.5f * L, 0.008f, 5.0f);
    CHECK (m.isTouched());
    CHECK (m.getModeT60 (0) < 0.1f * t1);  // antinode under the finger: gone in a few periods
    CHECK (m.getModeT60 (1) > 0.8f * t2);  // node: barely touched (the finger has a width)
    CHECK (m.getModeT60 (3) > 0.6f * t4);
    m.setTouch (0.5f * L, 0.008f, 0.0f);
    CHECK_FALSE (m.isTouched());
    CHECK (m.getModeT60 (0) == t1);
}

TEST_CASE ("Harmonic plan: natural where one fits, else artificial", "[harmonics]")
{
    BassEngine e;
    e.prepare (kFs);
    auto plan = e.planHarmonic (40, -1); // E2: octave harmonic of the E string
    CHECK (plan.string == 0);
    CHECK (plan.partial == 2);
    CHECK (plan.stopNote == 28);
    plan = e.planHarmonic (52, -1); // E3: the A string's 3rd beats the E string's 4th
    CHECK (plan.string == 1);
    CHECK (plan.partial == 3);
    plan = e.planHarmonic (56, -1); // G#3: 5th partial of E (14 cents flat, within reach)
    CHECK (plan.string == 0);
    CHECK (plan.partial == 5);
    plan = e.planHarmonic (62, 2); // D4 forced onto the D string: its 4th partial
    CHECK (plan.string == 2);
    CHECK (plan.partial == 4);
    plan = e.planHarmonic (41, -1); // F2: no natural harmonic, so artificial over F1
    CHECK (plan.string == -1);
    CHECK (plan.partial == 2);
    CHECK (plan.stopNote == 29);
    CHECK (e.planHarmonic (30, -1).partial == 0); // too low for any harmonic
}

TEST_CASE ("Plucked harmonics: the open fundamental is gone, the harmonic rings on", "[harmonics]")
{
    for (int note : { 40, 47, 52, 62 })
    {
        CAPTURE (note);
        const auto t = play (note, true);
        const double f = midiToHz (note, 440.0);
        const double open = midiToHz (kOpenStringMidi[(size_t) t.string], 440.0);
        CHECK (std::abs (centsOff (t.drive, f)) < 10.0);
        const double aNote = test::toneAmplitude (t.drive, 20000, 24000, f, kFs);
        const double aOpen = test::toneAmplitude (t.drive, 20000, 24000, open, kFs);
        CHECK (test::toDb (aOpen / aNote) < -30.0);
        // The finger leaves after kTouchHold: an open harmonic rings, unlike a stopped note.
        const double early = test::toneAmplitude (t.drive, 19200, 4800, f, kFs);
        const double late = test::toneAmplitude (t.drive, 72000, 4800, f, kFs);
        CHECK (test::toDb (late / early) > -30.0);
    }
    // Artificial harmonic (F2 = F1 stopped, touched halfway): F1 itself is damped away.
    const auto t = play (41, true);
    const double aNote = test::toneAmplitude (t.drive, 20000, 24000, midiToHz (41, 440.0), kFs);
    const double aStop = test::toneAmplitude (t.drive, 20000, 24000, midiToHz (29, 440.0), kFs);
    CHECK (test::toDb (aStop / aNote) < -25.0);
}

TEST_CASE ("Bowed harmonics speak at the harmonic's pitch", "[harmonics][arco]")
{
    for (int note : { 40, 47, 52, 56, 62 })
    {
        CAPTURE (note);
        const auto t = play (note, true, true);
        const double f = midiToHz (note, 440.0);
        const double open = midiToHz (kOpenStringMidi[(size_t) t.string], 440.0);
        CHECK (std::abs (centsOff (t.drive, f)) < 20.0);
        const double aNote = test::toneAmplitude (t.drive, 20000, 24000, f, kFs);
        const double aOpen = test::toneAmplitude (t.drive, 20000, 24000, open, kFs);
        CHECK (test::toDb (aOpen / aNote) < -20.0);
    }
}

TEST_CASE ("Harmonics: G#0 held, the parameter, and the touch lifting", "[harmonics][performance]")
{
    auto perf = std::make_unique<Performer>();
    perf->prepare (kFs);
    auto& e = perf->getEngine();
    std::vector<float> buf (256);
    auto midi = [&] (uint8_t s, uint8_t d1, uint8_t d2) {
        const auto ev = PerformanceEvent::midi (0, s, d1, d2);
        perf->render (buf.data(), (int) buf.size(), &ev, 1);
    };
    midi (0x90, (uint8_t) midimap::kHarmonicKey, 100); // hold G#0
    midi (0x90, 40, 100);
    int s = e.stringOfNote (40);
    REQUIRE (s == 0); // the E string's octave harmonic, not the stopped E2
    CHECK (e.isStringTouched (0));
    CHECK (e.hybridString (0).currentSemitones() == 0.0f);
    midi (0x80, 40, 0);
    CHECK_FALSE (e.isStringTouched (0));
    midi (0x80, (uint8_t) midimap::kHarmonicKey, 0); // release G#0: ordinary notes again
    midi (0x90, 40, 100);
    s = e.stringOfNote (40);
    REQUIRE (s >= 0);
    CHECK_FALSE (e.isStringTouched (s));
    CHECK (e.hybridString (s).currentSemitones() > 0.0f);
    midi (0x80, 40, 0);

    // The parameter makes every note a harmonic; a plucked one lifts the finger by itself.
    BassEngine eng;
    eng.prepare (kFs);
    EngineParams p;
    p.harmonics = true;
    eng.setParams (p);
    eng.noteOn (52, 0.8f);
    s = eng.stringOfNote (52);
    REQUIRE (s == 1);
    CHECK (eng.isStringTouched (1));
    std::vector<float> out ((size_t) (0.35 * kFs));
    eng.render (out.data(), (int) out.size());
    CHECK_FALSE (eng.isStringTouched (1));
    // A bowed harmonic keeps the finger down while held.
    p.articulation = Articulation::arco;
    eng.setParams (p);
    eng.noteOn (40, 0.8f);
    eng.render (out.data(), (int) out.size());
    CHECK (eng.isStringTouched (0));
    eng.noteOff (40);
    // The finger stays while the bow lifts (without it the bow would sound the fundamental),
    // then leaves.
    CHECK (eng.isStringTouched (0));
    eng.render (out.data(), (int) out.size());
    CHECK_FALSE (eng.isStringTouched (0));
    // An ordinary note on a touched string lifts the touch.
    p.harmonics = false;
    eng.setParams (p);
    eng.noteOn (40, 0.8f);
    eng.noteOn (31, 0.8f, NoteOptions { 0 });
    CHECK_FALSE (eng.isStringTouched (0));
}

TEST_CASE ("Eco engine: harmonics are pure, quieter plucks at the harmonic's pitch", "[harmonics][eco]")
{
    constexpr double fs = 48000.0;
    struct Tone { double rms, h2, h3; int string; };
    auto play = [] (int note, bool harmonic) {
        auto e = std::make_unique<ssn::BassEngine>();
        e->prepare (fs);
        ssn::EngineParams p;
        p.mode = ssn::EngineMode::eco;
        p.harmonics = harmonic;
        e->setParams (p);
        e->noteOn (note, 0.8f);
        Tone t;
        t.string = e->stringOfNote (note);
        std::vector<float> out (24000);
        e->render (out.data(), (int) out.size());
        double s = 0.0;
        for (size_t i = 0; i < 4800; ++i)
            s += (double) out[i] * out[i];
        const double f = ssn::midiToHz (note, 440.0);
        const double a1 = ssn::test::toneAmplitude (out, 4800, 9600, f, fs);
        t.rms = 10.0 * std::log10 (s / 4800.0);
        t.h2 = ssn::test::toDb (ssn::test::toneAmplitude (out, 4800, 9600, 2.0 * f, fs) / a1);
        t.h3 = ssn::test::toDb (ssn::test::toneAmplitude (out, 4800, 9600, 3.0 * f, fs) / a1);
        return t;
    };
    for (int note : { 40, 52, 57 })
    {
        CAPTURE (note);
        const auto pizz = play (note, false), harm = play (note, true);
        CHECK (harm.string != pizz.string);    // the natural harmonic's string (E2 on E, …)
        CHECK (harm.h2 < pizz.h2 - 10.0);      // purer
        CHECK (harm.h3 < pizz.h3 - 10.0);
        CHECK (harm.rms < pizz.rms - 2.0);     // quieter
        CHECK (harm.rms > pizz.rms - 12.0);
    }
    CHECK (play (69, true).string >= 0);       // above the stopped range: still playable as a harmonic
}

TEST_CASE ("A slapped harmonic (touch over the fingerboard contact) stays stable and decays", "[harmonics]")
{
    for (int note : { 40, 47, 45 })
    {
        CAPTURE (note);
        BassEngine eng;
        eng.prepare (kFs);
        EngineParams p;
        p.harmonics = true;
        p.articulation = Articulation::slap;
        eng.setParams (p);
        eng.noteOn (note, 1.0f);
        std::vector<float> out ((size_t) (2.0 * kFs));
        eng.render (out.data(), (int) out.size());
        double early = 0.0, late = 0.0;
        bool finite = true;
        for (size_t i = 0; i < out.size(); ++i)
        {
            finite = finite && std::isfinite (out[i]);
            (i < (size_t) (0.5 * kFs) ? early : late) += (double) out[i] * out[i];
        }
        CHECK (finite);
        CHECK (late / 3.0 < early / 4.0); // per-second energy falls
    }
}

TEST_CASE ("Harmonics speak with slap, snap and thumb too", "[harmonics]")
{
    // These techniques strike at their own places; for a harmonic the strike moves to an
    // antinode of its partial (a node, e.g. slap at 0.26 m for E3 on the E string, is silent).
    auto peak = [] (Articulation art) {
        BassEngine eng;
        eng.prepare (kFs);
        EngineParams p;
        p.harmonics = true;
        p.sympathetic = 0.0f;
        p.articulation = art;
        eng.setParams (p);
        NoteOptions o;
        o.forcedString = 0;
        eng.noteOn (52, 0.8f, o); // E3: the 4th partial of the open E
        std::vector<float> out ((size_t) (0.5 * kFs));
        eng.render (out.data(), (int) out.size());
        float m = 0.0f;
        for (size_t i = (size_t) (0.2 * kFs); i < out.size(); ++i) // the ring, not the attack noise
            m = std::max (m, std::abs (out[i]));
        return m;
    };
    const float pizz = peak (Articulation::pizz);
    for (auto art : { Articulation::slap, Articulation::snap, Articulation::thumb })
    {
        CAPTURE ((int) art);
        CHECK (peak (art) > 0.3f * pizz);
    }
}

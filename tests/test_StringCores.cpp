// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "TestUtils.h"
#include "ssn/FdtdString.h"
#include "ssn/ModalString.h"

#include <cmath>
#include <random>

using namespace ssn;

namespace
{
StringSetup makeSetup (int string, float semis, MaterialId mat = MaterialId::steel)
{
    StringSetup s;
    s.stringIndex = string;
    s.semitones = semis;
    s.material = &getMaterial (mat);
    return s;
}

template <typename Core>
std::vector<float> render (Core& c, double fs, double seconds)
{
    std::vector<float> out ((size_t) (seconds * fs));
    for (auto& v : out)
    {
        c.tick (0.0f);
        v = c.bridgeForce();
    }
    return out;
}

/** Hann-windowed single-bin DFT magnitude (low leakage from neighbouring partials). */
double hannTone (const std::vector<float>& x, size_t start, size_t len, double f, double fs)
{
    double re = 0.0, im = 0.0;
    const double w = 2.0 * 3.14159265358979323846 * f / fs;
    for (size_t i = 0; i < len; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (2.0 * 3.14159265358979323846 * (double) i / (double) len);
        re += win * x[start + i] * std::cos (w * (double) i);
        im -= win * x[start + i] * std::sin (w * (double) i);
    }
    return std::sqrt (re * re + im * im);
}

/** Deviation (cents) of the fundamental partial from expectedF: fine Goertzel scan of the
    first partial alone (autocorrelation is biased by the stretched upper partials). */
double measureCents (const std::vector<float>& x, double fs, double expectedF)
{
    const size_t start = (size_t) (0.1 * fs), len = (size_t) (1.2 * fs);
    double best = -1.0, bestC = 0.0, prev = 0.0, next = 0.0;
    std::vector<double> amp;
    for (int i = 0; i <= 400; ++i)
        amp.push_back (hannTone (x, start, len, expectedF * std::pow (2.0, (i - 200) * 0.05 / 1200.0), fs));
    int bi = 1;
    for (int i = 1; i < 400; ++i)
        if (amp[(size_t) i] > amp[(size_t) bi])
            bi = i;
    best = amp[(size_t) bi];
    prev = amp[(size_t) bi - 1];
    next = amp[(size_t) bi + 1];
    const double d = prev - 2.0 * best + next;
    bestC = (bi - 200) * 0.05 + (std::abs (d) > 1e-30 ? 0.5 * (prev - next) / d * 0.05 : 0.0);
    return bestC;
}

/** T60 of the component at f from its level in two windows. */
double measureT60 (const std::vector<float>& x, double fs, double f, double t1, double t2)
{
    const size_t len = (size_t) (std::round (0.2 * fs * f) / f); // whole periods, ≥ 0.2 s
    const double a1 = test::toneAmplitude (x, (size_t) (t1 * fs), len, f, fs);
    const double a2 = test::toneAmplitude (x, (size_t) (t2 * fs), len, f, fs);
    return 60.0 * (t2 - t1) / (test::toDb (a1) - test::toDb (a2));
}
} // namespace

TEST_CASE ("Modal string: partials follow f0*m*sqrt(1+B*m^2)", "[modal][tuning]")
{
    ModalString m;
    m.prepare (48000.0);
    const auto setup = makeSetup (0, 3.0f);
    m.configure (setup);
    const double f0 = setup.f0(), B = setup.inharmonicity();
    REQUIRE (m.getNumModes() > 50);
    for (int i : { 0, 1, 4, 19, 49 })
    {
        const double mm = i + 1;
        const double expected = mm * f0 * std::sqrt (1.0 + B * mm * mm);
        CHECK (std::abs (1200.0 * std::log2 (m.getModeFrequency (i) / expected)) < 0.01);
    }
}

TEST_CASE ("Modal string: in tune and decaying at the material T60", "[modal][tuning][decay]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const int string = GENERATE (0, 1, 2, 3);
    const float semis = GENERATE (0.0f, 7.0f);

    ModalString m;
    m.prepare (fs);
    const auto setup = makeSetup (string, semis);
    m.configure (setup);
    m.pluck (PluckParams {}, 1.0f);
    const auto out = render (m, fs, 1.6);

    const double f1 = m.getModeFrequency (0);
    const double cents = measureCents (out, fs, setup.f0() * std::sqrt (1.0 + setup.inharmonicity()));
    const double t60 = measureT60 (out, fs, f1, 0.3, 0.3 + std::min (0.9, 0.5 * m.getModeT60 (0)));
    const double target = m.getModeT60 (0);
    INFO ("fs=" << fs << " string=" << string << " semis=" << semis << " cents=" << cents
                << " t60=" << t60 << " target=" << target);
    CHECK (std::abs (cents) < 1.0);
    CHECK (std::abs (20.0 * std::log10 (t60 / target)) < 1.5);
}

TEST_CASE ("FDTD string: grid, tuning and decay", "[fdtd][tuning][decay]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const int string = GENERATE (0, 1, 2, 3);
    const float semis = GENERATE (0.0f, 7.0f, 19.0f);

    FdtdString s;
    s.prepare (fs);
    const auto setup = makeSetup (string, semis);
    s.configure (setup);
    REQUIRE (s.getNumPoints() >= 4);
    REQUIRE (s.getNumPoints() <= FdtdString::kMaxPoints);

    PluckParams p;
    p.verticalFraction = 1.0f;
    p.amplitude = 0.0005f; // small: stays clear of the board
    s.pluck (p, 1.0f);
    const auto out = render (s, fs, 1.6);

    const double detune = std::pow (2.0, setup.material->polDetuneCents / 1200.0);
    const double fExp = setup.f0() * std::sqrt (1.0 + setup.inharmonicity()) * detune;
    const double cents = measureCents (out, fs, fExp);
    const double target = setup.material->t60 ((float) fExp, true) / (1.0 + setup.stopDamping ((float) fExp)
                                                                                 * setup.material->t60 ((float) fExp, true) / 6.9078);
    const double t60 = measureT60 (out, fs, fExp, 0.3, 0.3 + std::min (0.9, 0.5 * target));
    INFO ("fs=" << fs << " string=" << string << " semis=" << semis << " N=" << s.getNumPoints()
                << " cents=" << cents << " t60=" << t60 << " target=" << target);
    CHECK (std::abs (cents) < 1.0);
    CHECK (std::abs (20.0 * std::log10 (t60 / target)) < 1.5);
    CHECK (s.getMaxPenetration() == 0.0f);
}

TEST_CASE ("FDTD string: slaps hit the fingerboard and stay bounded", "[fdtd][collision]")
{
    const double fs = GENERATE (44100.0, 96000.0);
    const int string = GENERATE (0, 1, 2, 3);
    FdtdString s;
    s.prepare (fs);
    s.configure (makeSetup (string, 0.0f));

    PluckParams p;
    p.verticalFraction = 1.0f;
    p.amplitude = 0.012f;
    p.position = 0.30f;
    s.pluck (p, 1.0f);

    double peakContact = 0.0, peakBridge = 0.0;
    for (int i = 0; i < (int) (0.5 * fs); ++i)
    {
        s.tick (s.tensionShare());
        REQUIRE (std::isfinite (s.bridgeForce()));
        peakContact = std::max (peakContact, (double) std::abs (s.contactForce()));
        peakBridge = std::max (peakBridge, (double) std::abs (s.bridgeForce()));
    }
    INFO ("string=" << string << " contact=" << peakContact << " bridge=" << peakBridge
                    << " penetration=" << s.getMaxPenetration());
    CHECK (peakContact > 1.0);
    CHECK (peakBridge < 1000.0);
    CHECK (s.getMaxPenetration() < 0.001f);
}

TEST_CASE ("FDTD string: randomised plucks, slides and forces never blow up", "[fdtd][fuzz]")
{
    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> u01 (0.0f, 1.0f);
    int failures = 0;
    for (int run = 0; run < 120; ++run)
    {
        const double fs = (run % 3 == 0) ? 44100.0 : (run % 3 == 1 ? 48000.0 : 96000.0);
        FdtdString s;
        s.prepare (fs);
        auto setup = makeSetup (run % 4, std::floor (u01 (rng) * 20.0f), (MaterialId) (run % 3));
        setup.actionScale = 0.4f + u01 (rng);
        s.configure (setup);
        PluckParams p;
        p.verticalFraction = u01 (rng);
        p.amplitude = 0.002f + 0.012f * u01 (rng);
        p.position = 0.05f + 0.5f * u01 (rng);
        p.width = 0.15f * u01 (rng);
        p.releaseTime = 0.0002f + 0.006f * u01 (rng);
        s.pluck (p, 1.0f);
        const float slideTo = setup.semitones + (u01 (rng) - 0.5f) * 4.0f;
        bool ok = true;
        for (int i = 0; i < (int) (0.15 * fs) && ok; ++i)
        {
            if (i == (int) (0.02 * fs))
                s.setExternalForce (p.position, 0.08f, -30.0f * u01 (rng));
            if (i == (int) (0.027 * fs))
                s.setExternalForce (p.position, 0.08f, 0.0f);
            if (i > (int) (0.05 * fs) && i % 64 == 0)
            {
                auto g = setup;
                g.semitones = std::max (0.0f, setup.semitones + (slideTo - setup.semitones) * (float) i / (float) (0.15 * fs));
                s.configure (g, true);
            }
            s.tick (s.tensionShare());
            ok = std::isfinite (s.bridgeForce()) && std::abs (s.bridgeForce()) < 1.0e4f
                 && s.getMaxPenetration() < 0.002f;
        }
        if (! ok)
        {
            ++failures;
            UNSCOPED_INFO ("run " << run << " failed");
        }
    }
    CHECK (failures == 0);
}

TEST_CASE ("String cores go idle and output exact zeros after decay", "[modal][fdtd][idle]")
{
    ModalString m;
    FdtdString f;
    m.prepare (48000.0);
    f.prepare (48000.0);
    auto setup = makeSetup (2, 5.0f);
    m.configure (setup);
    f.configure (setup);
    m.pluck (PluckParams {}, 1.0f);
    f.pluck (PluckParams {}, 1.0f);
    m.setMuteDamping (100.0f);
    f.setMuteDamping (100.0f);
    for (int i = 0; i < 48000; ++i)
    {
        m.tick (0.0f);
        f.tick (0.0f);
    }
    CHECK_FALSE (m.isActive());
    CHECK_FALSE (f.isActive());
    CHECK (m.bridgeForce() == 0.0f);
    CHECK (f.bridgeForce() == 0.0f);
}

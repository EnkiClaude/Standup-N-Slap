// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "TestUtils.h"
#include "ssn/WaveguideString.h"

#include <cmath>

using namespace ssn;

namespace
{
std::vector<float> renderPluck (WaveguideString& s, double fs, float f0, double seconds, float amp = 0.8f)
{
    s.pluck (f0, amp);
    std::vector<float> out ((size_t) (seconds * fs));
    for (auto& v : out)
        v = s.processSample();
    return out;
}
} // namespace

TEST_CASE ("Waveguide string is in tune to within 1 cent across the bass range", "[string][tuning]")
{
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    const float f0 = GENERATE (41.2034f, 55.0f, 73.4162f, 97.9989f, 196.0f, 392.0f);
    const float brightness = GENERATE (0.0f, 0.6f, 1.0f);

    WaveguideString s;
    s.prepare (fs, 30.0f);
    StringParams p;
    p.brightness = brightness;
    p.t60Seconds = 6.0f;
    s.setParams (p);

    const auto out = renderPluck (s, fs, f0, 1.0);
    const double expectedLag = fs / f0;
    const double lag = test::estimatePeriod (out, (size_t) (0.2 * fs), (size_t) (8 * expectedLag), expectedLag);
    const double cents = 1200.0 * std::log2 (expectedLag / lag);

    INFO ("fs=" << fs << " f0=" << f0 << " brightness=" << brightness << " error=" << cents << " cents");
    CHECK (std::abs (cents) < 1.0);
    CHECK (std::abs (s.getLoopDelaySamples() - expectedLag) < 1e-6);
}

TEST_CASE ("Fundamental decays at the requested T60", "[string][decay]")
{
    const double fs = 48000.0;
    const float f0 = GENERATE (41.2034f, 55.0f, 98.0f);
    const float t60 = GENERATE (1.5f, 3.0f);

    WaveguideString s;
    s.prepare (fs, 30.0f);
    StringParams p;
    p.t60Seconds = t60;
    p.brightness = 0.6f;
    s.setParams (p);

    const auto out = renderPluck (s, fs, f0, 1.6);
    const auto window = (size_t) std::round (20.0 * fs / f0);
    const double a0 = test::toneAmplitude (out, (size_t) (0.1 * fs), window, f0, fs);
    const double a1 = test::toneAmplitude (out, (size_t) (1.1 * fs), window, f0, fs);
    const double measuredDropDb = test::toDb (a0) - test::toDb (a1);
    const double expectedDropDb = 60.0 / t60; // over 1 second

    INFO ("f0=" << f0 << " t60=" << t60 << " measured=" << measuredDropDb << " expected=" << expectedDropDb);
    CHECK (std::abs (measuredDropDb - expectedDropDb) < 1.5);
}

TEST_CASE ("Releasing the string damps it quickly and it goes idle", "[string][release]")
{
    const double fs = 48000.0;
    WaveguideString s;
    s.prepare (fs, 30.0f);
    StringParams p;
    p.releaseT60 = 0.08f;
    s.setParams (p);

    s.pluck (55.0f, 0.8f);
    for (int i = 0; i < (int) (0.1 * fs); ++i)
        s.processSample();
    s.release();

    float peakAfter = 0.0f;
    for (int i = 0; i < (int) (2.0 * fs); ++i)
    {
        const float v = s.processSample();
        if (i > (int) (0.3 * fs))
            peakAfter = std::max (peakAfter, std::abs (v));
    }
    CHECK (peakAfter < 0.8f * 1.0e-2f); // > 40 dB down 0.3 s after release
    CHECK_FALSE (s.isActive());
}

TEST_CASE ("String output stays bounded and finite for extreme parameters", "[string][stability]")
{
    const double fs = 44100.0;
    WaveguideString s;
    s.prepare (fs, 25.0f);

    for (float brightness : { 0.0f, 1.0f })
        for (float t60 : { 0.01f, 30.0f })
            for (float beta : { 0.0f, 0.5f, 1.0f })
                for (float width : { 0.0f, 0.5f })
                {
                    StringParams p { t60, brightness, beta, width, 0.08f };
                    s.setParams (p);
                    s.pluck (30.0f, 1.0f);
                    for (int i = 0; i < 20000; ++i)
                    {
                        const float v = s.processSample();
                        REQUIRE (std::isfinite (v));
                        REQUIRE (std::abs (v) < 4.0f);
                    }
                }
}

TEST_CASE ("Changing brightness on a ringing note keeps it in tune", "[string][tuning]")
{
    // The ringing note keeps its integer delay where the allpass can cover the change (a jump
    // of the read tap would click); the loop must stay exactly tuned either way.
    const double fs = 48000.0;
    const float f0 = GENERATE (41.2034f, 55.0f, 73.4162f, 97.9989f, 196.0f);
    WaveguideString s;
    s.prepare (fs, 30.0f);
    StringParams p;
    p.brightness = 0.6f;
    p.t60Seconds = 6.0f;
    s.setParams (p);
    s.pluck (f0, 1.0f);
    for (int i = 0; i < 4800; ++i)
        s.processSample();
    for (float b : { 0.0f, 0.3f, 1.0f, 0.55f })
    {
        p.brightness = b;
        s.setParams (p);
        for (int i = 0; i < 480; ++i)
            s.processSample();
        CAPTURE (f0, b);
        CHECK (std::abs (s.getLoopDelaySamples() - fs / f0) < 1e-6);
    }
}

TEST_CASE ("A pluck starts without a step, from silence and on a ringing string", "[string][click]")
{
    constexpr double fs = 48000.0;
    const float f0 = GENERATE (41.2034f, 98.0f, 220.0f);
    CAPTURE (f0);
    WaveguideString s;
    s.prepare (fs, 30.0f);
    float last = 0.0f;
    for (int pass = 0; pass < 2; ++pass)
    {
        CAPTURE (pass);
        s.pluck (f0, 1.0f, 1.0f, 0.002f);
        const float first = s.processSample();
        CHECK (std::abs (first - last) < 0.15f); // the loop used to start at the shape's peak: a step of 1
        for (int i = 0; i < 6007; ++i)
            last = s.processSample();
    }
}

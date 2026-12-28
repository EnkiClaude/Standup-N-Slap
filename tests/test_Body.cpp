// SPDX-License-Identifier: AGPL-3.0-only
// Phase 4: body and radiation, sympathetic strings, pickups, preamp and gain staging.
// The LTAS acceptance against the recorded corpus runs in Python
// (research/prototypes/ltas_fit.py, results in research/data/LTAS_phase4.txt); these tests
// pin the properties that matter so later changes cannot drift silently.
#include "TestUtils.h"
#include "ssn/Sympathetic.h"
#include "ssn/BassEngine.h"
#include "ssn/Denormals.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <cmath>
#include <vector>

using namespace ssn;
using namespace ssn::test;

namespace
{
/** Note on at 50 ms, held for `hold` s, released, then `tail` s more. */
std::vector<float> render (const EngineParams& p, double fs, int midi, float vel, double hold = 1.0, double tail = 0.0)
{
    BassEngine e;
    e.prepare (fs);
    e.setParams (p);
    const auto pre = (size_t) (0.05 * fs), nHold = (size_t) (hold * fs), nTail = (size_t) (tail * fs);
    std::vector<float> out (pre + nHold + nTail, 0.0f);
    e.render (out.data(), (int) pre);
    e.noteOn (midi, vel);
    e.render (out.data() + pre, (int) nHold);
    e.noteOff (midi);
    if (nTail > 0)
        e.render (out.data() + pre + nHold, (int) nTail);
    return out;
}

double peak (const std::vector<float>& x, size_t from = 0, size_t to = 0)
{
    to = to == 0 ? x.size() : to;
    double p = 0.0;
    for (size_t i = from; i < to; ++i)
        p = std::max (p, (double) std::abs (x[i]));
    return p;
}

double rms (const std::vector<float>& x, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += (double) x[i] * x[i];
    return std::sqrt (e / (double) (to - from));
}

/** 1/3-octave band levels (dB) 40 Hz–5 kHz via 6th-order band-pass filters, level-aligned
    (mean removed). */
std::vector<double> thirdOctaves (const std::vector<float>& x, double fs)
{
    std::vector<double> lv;
    for (int k = -14; k <= 7; ++k) // 40 Hz … 5 kHz
    {
        const double fc = 1000.0 * std::pow (2.0, k / 3.0);
        Biquad b1, b2, b3;
        const double q = 4.32;
        b1.design (Biquad::Type::bandPass, fs, fc, q);
        b2.design (Biquad::Type::bandPass, fs, fc, q);
        b3.design (Biquad::Type::bandPass, fs, fc, q);
        double e = 0.0;
        for (float v : x)
        {
            const float y = b3.process (b2.process (b1.process (v)));
            e += (double) y * y;
        }
        lv.push_back (10.0 * std::log10 (e + 1e-30));
    }
    double m = 0.0;
    for (double v : lv)
        m += v;
    m /= (double) lv.size();
    for (auto& v : lv)
        v -= m;
    return lv;
}

double rmsDiff (const std::vector<double>& a, const std::vector<double>& b)
{
    double e = 0.0;
    for (size_t i = 0; i < a.size(); ++i)
        e += (a[i] - b[i]) * (a[i] - b[i]);
    return std::sqrt (e / (double) a.size());
}

EngineParams only (const char* pickup, PiezoType t = PiezoType::bridgeFoot)
{
    EngineParams p;
    const std::string s (pickup);
    p.pickups.mic = s == "mic" ? 1.0f : 0.0f;
    p.pickups.piezo = s == "piezo" ? 1.0f : 0.0f;
    p.pickups.piezoType = t;
    p.pickups.magnetic = s == "magnetic" ? 1.0f : 0.0f;
    p.pickups.fingerboard = s == "fingerboard" ? 1.0f : 0.0f;
    return p;
}

/** A short phrase across the strings (pizz, two slaps): what an ABX listener would hear. */
std::vector<float> phrase (EngineParams p, double fs)
{
    BassEngine e;
    e.prepare (fs);
    e.setParams (p);
    std::vector<float> out ((size_t) (3.2 * fs), 0.0f);
    const int notes[] = { 28, 35, 40, 45, 43, 38, 33, 31 };
    size_t pos = 0;
    const auto step = (size_t) (0.35 * fs);
    for (int i = 0; i < 8; ++i)
    {
        if (i == 6)
            e.noteOn (14, 1.0f); // slap keyswitch for the last two
        e.noteOn (notes[i], 0.75f);
        e.render (out.data() + pos, (int) step);
        e.noteOff (notes[i]);
        pos += step;
    }
    e.render (out.data() + pos, (int) (out.size() - pos));
    return out;
}
} // namespace

TEST_CASE ("Body: missing fundamental on E, A0 support on A", "[body]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    EngineParams p;
    p.sympathetic = 0.0f;
    const auto pre = (size_t) (0.05 * fs);
    auto partials = [&] (int midi) {
        const auto x = render (p, fs, midi, 0.6f);
        const double f0 = 440.0 * std::pow (2.0, (midi - 69) / 12.0);
        std::array<double, 4> a {};
        for (int k = 0; k < 4; ++k)
            a[(size_t) k] = toDb (toneAmplitude (x, pre + (size_t) (0.1 * fs), (size_t) (0.5 * fs), f0 * (k + 1), fs));
        return a;
    };
    const auto e = partials (28), a = partials (33);
    INFO ("E1 partials 1-4: " << e[0] << " " << e[1] << " " << e[2] << " " << e[3]);
    INFO ("A1 partials 1-4: " << a[0] << " " << a[1] << " " << a[2] << " " << a[3]);
    // Corpus (REFERENCE_FINDINGS.md): E fundamental ~15 dB below the strongest partial;
    // on A1 the fundamental is often the strongest (A0 air mode nearby).
    const double eMax = std::max ({ e[1], e[2], e[3] });
    CHECK (e[0] < eMax - 8.0);
    CHECK (e[0] > eMax - 25.0);
    CHECK (a[0] > std::max ({ a[1], a[2], a[3] }) - 6.0);
}

TEST_CASE ("Body: floor shelf raises the low end only", "[body]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    EngineParams p, q;
    p.sympathetic = q.sympathetic = 0.0f;
    p.followThrough = q.followThrough = 0.0f; // no rest-stroke thump
    q.floorDb = 6.0f;
    const auto x = render (p, fs, 33, 0.6f), y = render (q, fs, 33, 0.6f);
    const auto pre = (size_t) (0.05 * fs), n = (size_t) (0.5 * fs);
    const double p8 = 440.0 * std::sqrt (1.0 + 1.2e-4 * 63.0); // partial 8 of the stiff A string
    const double lowGain = toDb (toneAmplitude (y, pre, n, 55.0, fs)) - toDb (toneAmplitude (x, pre, n, 55.0, fs));
    const double highGain = toDb (toneAmplitude (y, pre, n, p8, fs)) - toDb (toneAmplitude (x, pre, n, p8, fs));
    INFO ("55 Hz " << lowGain << " dB, 440 Hz " << highGain << " dB");
    CHECK (lowGain > 4.0);
    CHECK (lowGain < 7.0);
    CHECK (std::abs (highGain) < 0.6);
}

TEST_CASE ("Sympathetic strings ring after a note is damped", "[body][sympathetic]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    // G2 on the open G string: its 3rd partial (294 Hz) meets the open D string's 4th.
    EngineParams on, off;
    off.sympathetic = 0.0f;
    on.followThrough = off.followThrough = 0.0f; // a rest stroke would damp the D string
    const auto a = render (on, fs, 43, 0.8f, 1.0, 1.0), b = render (off, fs, 43, 0.8f, 1.0, 1.0);
    const auto pre = (size_t) (0.05 * fs), rel = pre + (size_t) fs;
    const double notePeak = peak (a, 0, rel);
    // 0.3–0.8 s after the release the played string is ~40 dB down (release T60 0.15 s).
    const double ringOn = rms (a, rel + (size_t) (0.3 * fs), rel + (size_t) (0.8 * fs));
    const double ringOff = rms (b, rel + (size_t) (0.3 * fs), rel + (size_t) (0.8 * fs));
    INFO ("after release: with " << toDb (ringOn / notePeak) << " dB, without " << toDb (ringOff / notePeak) << " dB re note peak");
    CHECK (toDb (ringOn / notePeak) > toDb (ringOff / notePeak) + 10.0);
    CHECK (toDb (ringOn / notePeak) < -25.0); // audible but well under the note
    CHECK (toDb (ringOn / notePeak) > -60.0);
    // While the note sounds, the sympathetic contribution is small.
    const double during = rms (a, pre + (size_t) (0.1 * fs), pre + (size_t) (0.6 * fs));
    const double duringOff = rms (b, pre + (size_t) (0.1 * fs), pre + (size_t) (0.6 * fs));
    CHECK (std::abs (toDb (during / duringOff)) < 1.5);
}

TEST_CASE ("Pickups are calibrated to the microphone level", "[pickups]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    const auto pre = (size_t) (0.05 * fs);
    // Mean RMS level (dB) over pizz and slap notes across the strings: the microphone is
    // uneven (A0 lifts C2, the missing fundamental drops A2), so one note would mislead.
    auto level = [&] (EngineParams p) {
        double sum = 0.0;
        const struct { int midi; float vel; Articulation art; } notes[] = {
            { 36, 0.6f, Articulation::pizz }, { 45, 0.8f, Articulation::pizz }, { 28, 0.8f, Articulation::slap },
            { 40, 0.8f, Articulation::slap }, { 55, 0.8f, Articulation::slap } };
        for (const auto& n : notes)
        {
            p.articulation = n.art;
            const auto x = render (p, fs, n.midi, n.vel);
            sum += toDb (rms (x, pre, pre + (size_t) fs));
        }
        return sum / 5.0;
    };
    const double mic = level (only ("mic"));
    const double foot = level (only ("piezo", PiezoType::bridgeFoot));
    const double wing = level (only ("piezo", PiezoType::bridgeWing));
    const double adj = level (only ("piezo", PiezoType::adjuster));
    const double mag = level (only ("magnetic"));
    const double fb = level (only ("fingerboard"));
    INFO ("mean level: mic " << mic << ", foot " << foot << ", wing " << wing << ", adjuster " << adj << ", magnetic "
                             << mag << ", fingerboard " << fb << " dBFS");
    for (double v : { foot, wing, adj, mag, fb })
        CHECK (std::abs (v - mic) < 2.5);
}

TEST_CASE ("Pickups sound clearly different", "[pickups]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    const std::vector<EngineParams> ps { only ("mic"), only ("piezo", PiezoType::bridgeFoot),
                                         only ("piezo", PiezoType::bridgeWing), only ("piezo", PiezoType::adjuster),
                                         only ("magnetic"), only ("fingerboard") };
    const char* names[] = { "mic", "foot", "wing", "adjuster", "magnetic", "fingerboard" };
    std::vector<std::vector<double>> spectra;
    for (const auto& p : ps)
        spectra.push_back (thirdOctaves (phrase (p, fs), fs));
    for (size_t i = 0; i < ps.size(); ++i)
        for (size_t j = i + 1; j < ps.size(); ++j)
        {
            const double d = rmsDiff (spectra[i], spectra[j]);
            INFO (names[i] << " vs " << names[j] << ": " << d << " dB RMS (1/3 octave, 40 Hz-5 kHz)");
            CHECK (d > 3.0); // well above the ~1 dB just-noticeable spectral difference
        }
}

TEST_CASE ("Magnetic pickup needs steel strings", "[pickups]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    const auto pre = (size_t) (0.05 * fs);
    auto p = only ("magnetic");
    const auto steel = render (p, fs, 36, 0.6f);
    p.material = MaterialId::gut;
    const auto gut = render (p, fs, 36, 0.6f);
    const double d = toDb (rms (gut, pre, pre + (size_t) fs) / rms (steel, pre, pre + (size_t) fs));
    INFO ("gut re steel " << d << " dB");
    CHECK (d < -20.0);
}

TEST_CASE ("Preamp EQ and compression", "[preamp]")
{
    ScopedFlushDenormals ftz;
    const double fs = 48000.0;
    SECTION ("shelves and peak hit their gains")
    {
        Preamp pre;
        pre.prepare (fs);
        PreampSettings s;
        s.lowDb = 6.0f;
        s.highDb = -6.0f;
        s.midDb = 4.0f;
        s.midHz = 700.0f;
        pre.setSettings (s);
        auto gainAt = [&] (double f) {
            pre.reset();
            std::vector<float> x ((size_t) fs);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = (float) std::sin (2.0 * 3.14159265358979 * f * (double) i / fs);
            for (auto& v : x)
                v = pre.process (v);
            return toDb (toneAmplitude (x, x.size() / 2, x.size() / 2, f, fs));
        };
        CHECK (std::abs (gainAt (25.0) - 6.0) < 0.7);
        CHECK (std::abs (gainAt (15000.0) + 6.0) < 0.7);
        CHECK (std::abs (gainAt (700.0) - 4.0) < 0.7);
    }
    SECTION ("compression narrows the pizz-to-slap gap")
    {
        auto gap = [&] (float amount) {
            EngineParams p;
            p.preamp.compression = amount;
            const auto pz = render (p, fs, 40, 0.8f, 0.6);
            p.articulation = Articulation::slap;
            const auto sl = render (p, fs, 40, 0.8f, 0.6);
            const auto pre = (size_t) (0.05 * fs);
            return toDb (rms (sl, pre, pre + (size_t) (0.5 * fs)) / rms (pz, pre, pre + (size_t) (0.5 * fs)));
        };
        const double g0 = gap (0.0f), g1 = gap (1.0f);
        INFO ("slap re pizz RMS: " << g0 << " dB uncompressed, " << g1 << " dB at compression 1");
        CHECK (g1 < g0 - 4.0);
    }
}

TEST_CASE ("Gain staging: pizz sits in range, slaps keep headroom", "[level]")
{
    ScopedFlushDenormals ftz;
    const double fs = GENERATE (44100.0, 48000.0, 96000.0);
    for (int midi : { 28, 33, 38, 43, 55 })
    {
        EngineParams p;
        const double pz = toDb (peak (render (p, fs, midi, 0.8f, 0.5)));
        p.articulation = Articulation::slap;
        const double sl = toDb (peak (render (p, fs, midi, 0.8f, 0.5)));
        p.articulation = Articulation::snap;
        const double sn = toDb (peak (render (p, fs, midi, 1.0f, 0.5)));
        INFO ("fs " << fs << " midi " << midi << ": pizz " << pz << ", slap " << sl << ", snap (vel 1) " << sn << " dBFS");
        CHECK (pz > -30.0);
        CHECK (pz < -12.0);
        CHECK (sl < 0.0);
        CHECK (sn <= 0.0); // the soft ceiling holds even at full velocity
    }
}

TEST_CASE ("Sympathetic strings: switched off and on again, an old tail does not come back", "[body][sympathetic]")
{
    ssn::SympatheticStrings sym;
    sym.prepare (48000.0);
    for (int s = 0; s < ssn::kNumStrings; ++s)
        sym.configure (s, ssn::getMaterial (ssn::MaterialId::steel), 440.0f);
    sym.setLevel (1.0f);
    // Drive at the open A for a while: the A string rings along.
    double ringing = 0.0;
    for (int i = 0; i < 24000; ++i)
    {
        const float y = sym.process (0.1f * std::sin (2.0f * 3.14159265f * 55.0f * (float) i / 48000.0f));
        if (i > 23000)
            ringing = std::max (ringing, (double) std::abs (y));
    }
    REQUIRE (ringing > 0.0);
    sym.setLevel (0.0f);
    for (int i = 0; i < 4800; ++i)
        sym.process (0.0f);
    sym.setLevel (1.0f);
    double after = 0.0;
    for (int i = 0; i < 480; ++i)
        after = std::max (after, (double) std::abs (sym.process (0.0f)));
    CHECK (after < 1.0e-6 * ringing);
}

TEST_CASE ("Pickup levels glide when changed during a note", "[body][pickups]")
{
    ssn::BassEngine e;
    e.prepare (48000.0);
    ssn::EngineParams p;
    p.pickups.mic = 0.2f;
    p.pickups.piezo = 0.0f;
    e.setParams (p);
    e.noteOn (33, 0.8f);
    std::vector<float> a (24000), b (480);
    e.render (a.data(), (int) a.size());
    p.pickups.piezo = 2.0f; // a big jump, as an automation step or a switch-on
    e.setParams (p);
    e.render (b.data(), (int) b.size());
    float before = 0.0f, at = 0.0f;
    for (size_t i = a.size() - 480; i < a.size(); ++i)
        before = std::max (before, std::abs (a[i] - a[i - 1]));
    at = std::abs (b[0] - a.back());
    for (size_t i = 1; i < 32; ++i)
        at = std::max (at, std::abs (b[i] - b[i - 1]));
    INFO ("largest step before " << before << ", just after the change " << at);
    CHECK (at < 4.0f * before); // the louder pickup's own slope, faded in; a jump is about 270x
}

TEST_CASE ("A low pickup level turned up still fades in", "[body][pickups]")
{
    ssn::Pickups pk;
    pk.prepare (192000.0);
    ssn::PickupLevels l;
    l.piezo = 0.0f;
    pk.setLevels (l);
    pk.snapLevels();
    l.piezo = 0.003f; // about −50 dB
    pk.setLevels (l);
    ssn::PickupInputs in;
    for (int i = 0; i < 19200; ++i)
        pk.processStems (in);
    CHECK (std::abs (pk.mixLevels().piezo - 0.003f) < 3.0e-5f);
}

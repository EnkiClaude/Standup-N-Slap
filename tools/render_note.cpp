// SPDX-License-Identifier: AGPL-3.0-only
// Renders one note through ssn::BassEngine and prints the Phase 1 metrics used to
// calibrate it (research/data/REFERENCE_FINDINGS.md): peak level and the click level
// (> 2 kHz RMS over the first 30 ms, re the bridge-path note peak). See usage below.
#include "ssn/BassEngine.h"
#include "ssn/Biquad.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{
void writeWav24 (const char* path, const std::vector<float>& x, int fs)
{
    FILE* f = std::fopen (path, "wb");
    if (f == nullptr) { std::perror (path); std::exit (1); }
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    const uint32_t dataBytes = (uint32_t) x.size() * 3;
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + dataBytes); std::fwrite ("WAVE", 1, 4, f);
    std::fwrite ("fmt ", 1, 4, f); u32 (16); u16 (1); u16 (1); u32 ((uint32_t) fs);
    u32 ((uint32_t) fs * 3); u16 (3); u16 (24);
    std::fwrite ("data", 1, 4, f); u32 (dataBytes);
    for (float v : x)
    {
        const auto s = (int32_t) std::lround (std::fmax (-1.0, std::fmin (1.0, (double) v)) * 8388607.0);
        const uint8_t b[3] = { (uint8_t) (s & 0xff), (uint8_t) ((s >> 8) & 0xff), (uint8_t) ((s >> 16) & 0xff) };
        std::fwrite (b, 1, 3, f);
    }
    std::fclose (f);
}
} // namespace

namespace
{
struct Metrics { double notePeakDb, totalPeakDb, clickDb, clickRmsDb; };

std::vector<float> renderOne (const ssn::EngineParams& p, int fs, int midi, float vel, ssn::Articulation art,
                              int handPart, std::vector<float>* fb)
{
    ssn::BassEngine engine;
    engine.prepare (fs);
    auto q = p;
    q.articulation = art;
    engine.setParams (q);
    const int pre = fs / 20;
    std::vector<float> out ((size_t) (2.5 * fs), 0.0f), stem (out.size(), 0.0f);
    engine.render (out.data(), pre, ssn::StemOutputs { nullptr, nullptr, nullptr, stem.data() });
    if (handPart >= 0)
        engine.handSlap ((ssn::HandPart) handPart, vel);
    else
        engine.noteOn (midi, vel);
    engine.render (out.data() + pre, fs * 2, ssn::StemOutputs { nullptr, nullptr, nullptr, stem.data() + pre });
    engine.noteOff (midi);
    engine.render (out.data() + pre + fs * 2, (int) out.size() - pre - fs * 2,
                   ssn::StemOutputs { nullptr, nullptr, nullptr, stem.data() + pre + fs * 2 });
    if (fb != nullptr)
        *fb = stem;
    return out;
}

/** > 2 kHz energy over the first 30 ms: RMS re the bridge-path note peak, as in
    research/data/REFERENCE_FINDINGS.md (click level). */
double clickRms (const std::vector<float>& x, int fs)
{
    ssn::Biquad h1, h2;
    h1.design (ssn::Biquad::Type::highPass, fs, 2000.0, 0.5412);
    h2.design (ssn::Biquad::Type::highPass, fs, 2000.0, 1.3066);
    const int pre = fs / 20, n30 = (int) (0.03 * fs);
    double e = 0.0;
    for (int i = 0; i < pre + n30; ++i)
    {
        const float y = h2.process (h1.process (x[(size_t) i]));
        if (i >= pre)
            e += (double) y * y;
    }
    return std::sqrt (e / n30);
}

float peakOf (const std::vector<float>& x)
{
    float pk = 1e-12f;
    for (float v : x)
        pk = std::fmax (pk, std::fabs (v));
    return pk;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::puts ("usage: ssn_render_note out.wav midi [velocity] [pizz|thumb|slap|snap|ghost|palm|fingers|heel]\n"
                   "                       [neckLevel] [material] [sampleRate] [actionScale] [eco|standard]\n"
                   "writes out.wav (mic) and out.wav.fb.wav (fingerboard pickup stem)");
        return 1;
    }
    const char* path = argv[1];
    const int midi = std::atoi (argv[2]);
    const float vel = argc > 3 ? (float) std::atof (argv[3]) : 0.8f;
    const char* artName = argc > 4 ? argv[4] : "pizz";
    ssn::EngineParams p;
    if (argc > 5) p.neckLevel = (float) std::atof (argv[5]);
    if (argc > 6)
        p.material = std::strcmp (argv[6], "gut") == 0 ? ssn::MaterialId::gut
                     : std::strcmp (argv[6], "synthetic") == 0 ? ssn::MaterialId::synthetic
                                                               : ssn::MaterialId::steel;
    const int fs = argc > 7 ? std::atoi (argv[7]) : 48000;
    if (argc > 8) p.actionScale = (float) std::atof (argv[8]);
    if (argc > 9 && std::strcmp (argv[9], "eco") == 0) p.mode = ssn::EngineMode::eco;
    // Exploration overrides (used by research/prototypes/ltas_fit.py).
    auto envf = [] (const char* name, float& v) { if (const char* e = std::getenv (name)) v = (float) std::atof (e); };
    envf ("SSN_RELEASE", p.exciter.releaseTime);
    envf ("SSN_WIDTH", p.exciter.fingerWidth);
    envf ("SSN_POSITION", p.exciter.pluckPosition);
    envf ("SSN_ANGLE", p.exciter.pluckAngle);
    envf ("SSN_SYMPATHETIC", p.sympathetic);
    envf ("SSN_COMPRESSION", p.preamp.compression);
    envf ("SSN_FLOOR", p.floorDb);
    if (const char* pu = std::getenv ("SSN_PICKUP"))
    {
        // One pickup alone at level 1: mic | foot | wing | adjuster | magnetic | fingerboard
        const std::string s (pu);
        p.pickups.mic = s == "mic" ? 1.0f : 0.0f;
        p.pickups.piezo = (s == "foot" || s == "wing" || s == "adjuster") ? 1.0f : 0.0f;
        p.pickups.piezoType = s == "wing" ? ssn::PiezoType::bridgeWing
                              : s == "adjuster" ? ssn::PiezoType::adjuster : ssn::PiezoType::bridgeFoot;
        p.pickups.magnetic = s == "magnetic" ? 1.0f : 0.0f;
        p.pickups.fingerboard = s == "fingerboard" ? 1.0f : 0.0f;
    }

    ssn::Articulation art = ssn::Articulation::pizz;
    int handPart = -1;
    const char* names[] = { "pizz", "thumb", "slap", "snap", "ghost" };
    for (int i = 0; i < 5; ++i)
        if (std::strcmp (artName, names[i]) == 0)
            art = (ssn::Articulation) i;
    if (std::strcmp (artName, "palm") == 0) handPart = 0;
    if (std::strcmp (artName, "fingers") == 0) handPart = 1;
    if (std::strcmp (artName, "heel") == 0) handPart = 2;

    std::vector<float> fb;
    const auto out = renderOne (p, fs, midi, vel, art, handPart, &fb);
    auto noNeck = p;
    noNeck.neckLevel = 0.0f;
    noNeck.handSlapLevel = 0.0f;
    const auto bridgeOnly = renderOne (noNeck, fs, midi, vel, art, handPart, nullptr);
    for (float v : out)
        if (! std::isfinite (v)) { std::puts ("non-finite output"); return 1; }

    const double notePeak = peakOf (bridgeOnly), total = peakOf (out);
    const double click = clickRms (out, fs);
    double e = 0.0;
    const int pre = fs / 20;
    for (int i = pre; i < pre + fs; ++i)
        e += (double) out[(size_t) i] * out[(size_t) i];
    std::printf ("%s midi %d vel %.2f: note peak %.1f dBFS, total peak %.1f dBFS, click (>2 kHz RMS, 30 ms) %.1f dB re note peak, RMS (1 s) %.1f dBFS\n",
                 handPart >= 0 ? artName : names[(int) art], midi, (double) vel, 20.0 * std::log10 (notePeak),
                 20.0 * std::log10 (total), 20.0 * std::log10 (click / notePeak), 10.0 * std::log10 (e / fs + 1e-30));
    writeWav24 (path, out, fs);
    const float fbPeak = peakOf (fb);
    for (auto& v : fb)
        v *= 0.7f / fbPeak;
    writeWav24 ((std::string (path) + ".fb.wav").c_str(), fb, fs);
    return 0;
}

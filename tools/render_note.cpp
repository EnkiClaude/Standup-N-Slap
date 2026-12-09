// SPDX-License-Identifier: AGPL-3.0-only
// Renders one note through ssn::BassEngine and prints the Phase 1 metrics used to
// calibrate it (research/data/REFERENCE_FINDINGS.md): peak level and the click level
// (> 2 kHz RMS over the first 30 ms, re note peak).
//   usage: ssn_render_note out.wav midi [velocity] [pluckAngle] [neckLevel] [material] [sampleRate] [eco|standard]
#include "ssn/BassEngine.h"
#include "ssn/Biquad.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::puts ("usage: ssn_render_note out.wav midi [velocity] [pluckAngle] [neckLevel] [material] [sampleRate] [eco|standard]");
        return 1;
    }
    const char* path = argv[1];
    const int midi = std::atoi (argv[2]);
    const float vel = argc > 3 ? (float) std::atof (argv[3]) : 0.8f;
    ssn::EngineParams p;
    if (argc > 4) p.pluckAngle = (float) std::atof (argv[4]);
    if (argc > 5) p.neckLevel = (float) std::atof (argv[5]);
    if (argc > 6)
        p.material = std::strcmp (argv[6], "gut") == 0 ? ssn::MaterialId::gut
                     : std::strcmp (argv[6], "synthetic") == 0 ? ssn::MaterialId::synthetic
                                                               : ssn::MaterialId::steel;
    const int fs = argc > 7 ? std::atoi (argv[7]) : 48000;
    if (argc > 8 && std::strcmp (argv[8], "eco") == 0) p.mode = ssn::EngineMode::eco;

    ssn::BassEngine engine;
    engine.prepare (fs);
    engine.setParams (p);
    const int pre = fs / 20;
    std::vector<float> out ((size_t) (2.5 * fs), 0.0f);
    engine.render (out.data(), pre);
    engine.noteOn (midi, vel);
    engine.render (out.data() + pre, fs * 2);
    engine.noteOff (midi);
    engine.render (out.data() + pre + fs * 2, (int) out.size() - pre - fs * 2);

    float peak = 0.0f;
    for (float v : out)
    {
        if (! std::isfinite (v)) { std::puts ("non-finite output"); return 1; }
        peak = std::fmax (peak, std::fabs (v));
    }
    ssn::Biquad h1, h2;
    h1.design (ssn::Biquad::Type::highPass, fs, 2000.0, 0.5412);
    h2.design (ssn::Biquad::Type::highPass, fs, 2000.0, 1.3066);
    double e = 0.0;
    const int n30 = (int) (0.03 * fs);
    for (int i = 0; i < pre + n30; ++i)
    {
        const float y = h2.process (h1.process (out[(size_t) i]));
        if (i >= pre)
            e += (double) y * y;
    }
    const double clickDb = 10.0 * std::log10 (e / n30 + 1e-30) - 20.0 * std::log10 (peak + 1e-30);
    std::printf ("midi %d vel %.2f angle %.2f neck %.2f: peak %.1f dBFS, click (>2 kHz, 30 ms) %.1f dB re peak\n",
                 midi, (double) vel, (double) p.pluckAngle, (double) p.neckLevel, 20.0 * std::log10 (peak), clickDb);
    writeWav24 (path, out, fs);
    return 0;
}

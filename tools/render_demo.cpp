// SPDX-License-Identifier: AGPL-3.0-only
// Offline renderer: plays a short walking-bass line through ssn::BassEngine and
// writes a 24-bit mono WAV. Used for listening reviews and golden renders.
//   usage: ssn_render_demo out.wav [sampleRate] [eco|standard] [steel|synthetic|gut] [pluckAngle]
#include "ssn/BassEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
struct Note { double beat; double lengthBeats; int midi; float velocity; };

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
    const char* path = argc > 1 ? argv[1] : "demo.wav";
    const int fs = argc > 2 ? std::atoi (argv[2]) : 48000;
    const double bpm = 132.0, spb = 60.0 / bpm;

    // Two choruses-worth of a walking line over F blues changes (first 8 bars).
    const int line[] = { 29, 33, 36, 38,  39, 38, 36, 34,  29, 33, 36, 39,  41, 39, 38, 36,
                         34, 38, 41, 40,  39, 37, 35, 33,  29, 31, 33, 36,  38, 36, 34, 33 };
    std::vector<Note> notes;
    double beat = 0.0;
    for (int i = 0; i < 32; ++i, beat += 1.0)
        notes.push_back ({ beat, 0.9, line[i], (i % 4 == 0) ? 0.9f : 0.65f + 0.1f * (float) (i % 2) });
    notes.push_back ({ beat, 3.0, 29, 1.0f }); // final root, let it ring

    ssn::BassEngine engine;
    engine.prepare (fs);
    ssn::EngineParams p;
    p.mode = (argc > 3 && std::strcmp (argv[3], "eco") == 0) ? ssn::EngineMode::eco : ssn::EngineMode::standard;
    if (argc > 4)
        p.material = std::strcmp (argv[4], "gut") == 0         ? ssn::MaterialId::gut
                     : std::strcmp (argv[4], "synthetic") == 0 ? ssn::MaterialId::synthetic
                                                               : ssn::MaterialId::steel;
    if (argc > 5)
        p.pluckAngle = (float) std::atof (argv[5]);
    p.string.t60Seconds = 2.5f;
    p.string.brightness = 0.55f;
    p.string.pluckPosition = 0.27f;
    engine.setParams (p);

    const auto total = (size_t) ((beat + 4.0) * spb * fs);
    std::vector<float> out (total, 0.0f);

    struct Event { size_t sample; int midi; float vel; bool on; };
    std::vector<Event> events;
    for (const auto& n : notes)
    {
        events.push_back ({ (size_t) (n.beat * spb * fs), n.midi, n.velocity, true });
        events.push_back ({ (size_t) ((n.beat + n.lengthBeats) * spb * fs), n.midi, 0.0f, false });
    }
    std::sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.sample < b.sample || (a.sample == b.sample && ! a.on); });

    size_t pos = 0;
    for (const auto& e : events)
    {
        if (e.sample > pos) { engine.render (out.data() + pos, (int) (e.sample - pos)); pos = e.sample; }
        if (e.on) engine.noteOn (e.midi, e.vel); else engine.noteOff (e.midi);
    }
    engine.render (out.data() + pos, (int) (total - pos));

    float peak = 1e-9f;
    for (float v : out) { if (! std::isfinite (v)) { std::puts ("non-finite output"); return 1; } peak = std::fmax (peak, std::fabs (v)); }
    std::printf ("raw peak %.3f (%.1f dBFS)\n", (double) peak, 20.0 * std::log10 ((double) peak));
    for (float& v : out) v *= 0.7f / peak;

    writeWav24 (path, out, fs);
    std::printf ("wrote %s (%.1f s, peak normalised to -3 dBFS)\n", path, (double) total / fs);
    return 0;
}

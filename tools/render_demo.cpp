// SPDX-License-Identifier: AGPL-3.0-only
// Offline renderer: plays a short walking-bass line through ssn::BassEngine and
// writes a 24-bit mono WAV. Used for listening reviews and golden renders.
//   usage: ssn_render_demo out.wav [sampleRate] [eco|standard] [steel|synthetic|gut] [walk|rockabilly] [pluckAngle]
#include "ssn/BassEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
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
    const bool rockabilly = argc > 5 && std::strcmp (argv[5], "rockabilly") == 0;
    const double bpm = rockabilly ? 168.0 : 132.0, spb = 60.0 / bpm;

    std::vector<Note> notes;
    double beat = 0.0;
    if (! rockabilly)
    {
        // Two choruses-worth of a walking line over F blues changes (first 8 bars).
        const int line[] = { 29, 33, 36, 38,  39, 38, 36, 34,  29, 33, 36, 39,  41, 39, 38, 36,
                             34, 38, 41, 40,  39, 37, 35, 33,  29, 31, 33, 36,  38, 36, 34, 33 };
        for (int i = 0; i < 32; ++i, beat += 1.0)
            notes.push_back ({ beat, 0.9, line[i], (i % 4 == 0) ? 0.9f : 0.65f + 0.1f * (float) (i % 2) });
        notes.push_back ({ beat, 3.0, 29, 1.0f }); // final root, let it ring
    }
    else
    {
        // Rockabilly in E: slap-pull on every beat, hand slaps in between (palm / fingers
        // alternating, "double" feel), a snap to finish.
        notes.push_back ({ 0.0, 0.05, ssn::midimap::kKeyswitchFirst + (int) ssn::Articulation::slap, 1.0f });
        const int bars[][4] = { { 28, 32, 35, 37 }, { 28, 32, 35, 37 }, { 33, 37, 40, 42 }, { 28, 32, 35, 37 },
                                { 35, 39, 42, 44 }, { 33, 37, 40, 42 }, { 28, 32, 35, 37 }, { 35, 34, 33, 32 } };
        for (const auto& bar : bars)
            for (int i = 0; i < 4; ++i, beat += 1.0)
            {
                notes.push_back ({ beat, 0.45, bar[i], i == 0 ? 0.85f : 0.7f });
                notes.push_back ({ beat + 0.5, 0.05, i % 2 ? 86 : 84, 0.75f });
                notes.push_back ({ beat + 0.75, 0.05, 86, 0.45f });
            }
        notes.push_back ({ beat - 0.1, 0.05, ssn::midimap::kKeyswitchFirst + (int) ssn::Articulation::snap, 1.0f });
        notes.push_back ({ beat, 2.0, 28, 1.0f });
        beat += 1.0;
    }

    ssn::BassEngine engine;
    engine.prepare (fs);
    ssn::EngineParams p;
    p.mode = (argc > 3 && std::strcmp (argv[3], "eco") == 0) ? ssn::EngineMode::eco : ssn::EngineMode::standard;
    if (argc > 4)
        p.material = std::strcmp (argv[4], "gut") == 0         ? ssn::MaterialId::gut
                     : std::strcmp (argv[4], "synthetic") == 0 ? ssn::MaterialId::synthetic
                                                               : ssn::MaterialId::steel;
    if (rockabilly)
        p.actionScale = 0.65f; // slap players set the action low
    if (argc > 6)
        p.exciter.pluckAngle = (float) std::atof (argv[6]);
    p.string.t60Seconds = 2.5f;
    p.string.brightness = 0.55f;
    p.string.pluckPosition = 0.27f;
    // Phase 4 overrides (environment): SSN_PICKUP = mic | foot | wing | adjuster | magnetic |
    // fingerboard | blend (mic + adjuster piezo + fingerboard), SSN_COMPRESSION, SSN_SYMPATHETIC.
    if (const char* pu = std::getenv ("SSN_PICKUP"))
    {
        const std::string s (pu);
        const bool blend = s == "blend";
        p.pickups.mic = (s == "mic" || blend) ? 1.0f : 0.0f;
        p.pickups.piezo = (s == "foot" || s == "wing" || s == "adjuster") ? 1.0f : (blend ? 0.7f : 0.0f);
        p.pickups.piezoType = s == "wing" ? ssn::PiezoType::bridgeWing
                              : (s == "adjuster" || blend) ? ssn::PiezoType::adjuster : ssn::PiezoType::bridgeFoot;
        p.pickups.magnetic = s == "magnetic" ? 1.0f : 0.0f;
        p.pickups.fingerboard = s == "fingerboard" ? 1.0f : (blend ? 0.5f : 0.0f);
    }
    if (const char* c = std::getenv ("SSN_COMPRESSION"))
        p.preamp.compression = (float) std::atof (c);
    if (const char* c = std::getenv ("SSN_SYMPATHETIC"))
        p.sympathetic = (float) std::atof (c);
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
    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.sample < b.sample || (a.sample == b.sample && ! a.on); });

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

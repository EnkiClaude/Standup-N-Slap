// SPDX-License-Identifier: AGPL-3.0-only
// CPU benchmark of the string cores: % of one core per sounding string (target < 1 % at 48 kHz).
//   usage: ssn_bench [sampleRate]
#include "ssn/BassEngine.h"
#include "ssn/Denormals.h"
#include "ssn/HybridString.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace ssn;

namespace
{
template <typename F>
double percentOfCore (double fs, double seconds, F&& tick)
{
    const int n = (int) (fs * seconds);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < n; ++i)
        tick();
    const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return 100.0 * elapsed / seconds;
}
} // namespace

int main (int argc, char** argv)
{
    const double fs = argc > 1 ? std::atof (argv[1]) : 48000.0;
    ScopedFlushDenormals ftz;
    std::printf ("fs = %.0f Hz; %% of one core per string (2 s of a sustained note)\n", fs);
    std::printf ("%-8s %6s %8s %8s %8s %10s %10s\n", "string", "semis", "modes", "points", "modal%", "grid-only%", "hybrid%");
    double worst = 0.0;
    for (int s = 0; s < kNumStrings; ++s)
        for (float semis : { 0.0f, 7.0f, 19.0f })
        {
            StringSetup setup;
            setup.stringIndex = s;
            setup.semitones = semis;
            setup.material = &getMaterial (MaterialId::synthetic);
            PluckParams p;
            p.verticalFraction = 0.3f;

            ModalString m;
            m.prepare (fs);
            m.configure (setup);
            m.setMuteDamping (-0.5f); // keep sounding for the whole measurement
            m.pluck (p, 1.0f);
            volatile float sink = 0.0f;
            const double modal = percentOfCore (fs, 2.0, [&] { m.tick (0.0f); sink = sink + m.bridgeForce(); });

            HybridString g; // vertical always on the grid: the cost during an attack
            g.setStop (setup, 0.0f);
            g.prepare (fs);
            g.setLevelOfDetail (false);
            g.setMute (-0.5f);
            g.pluck (p, 1.0f);
            const double grid = percentOfCore (fs, 0.5, [&] { g.tick(); sink = sink + g.bridgeDrive(); });

            HybridString h; // normal: grid during the attack, modal once clear of the board
            h.setStop (setup, 0.0f);
            h.prepare (fs);
            h.setMute (-0.5f);
            h.pluck (p, 1.0f);
            const double hyb = percentOfCore (fs, 2.0, [&] { h.tick(); sink = sink + h.bridgeDrive(); });
            worst = hyb > worst ? hyb : worst;
            std::printf ("%-8d %6.0f %8d %8d %8.2f %10.2f %10.2f\n", s, (double) semis, m.getNumModes(),
                         g.vertical().getNumPoints(), modal, grid, hyb);
        }
    std::printf ("worst hybrid string (2 s note, level of detail on): %.2f %% of a core\n", worst);

    // Phase 4: the fixed per-sample cost of body, sympathetic strings, pickups and preamp
    // (no string sounding), and a whole engine playing a slap line.
    auto engineCost = [fs] (const EngineParams& p, bool play, float vibrato = 0.0f) {
        BassEngine e;
        e.prepare (fs);
        e.setParams (p);
        e.setVibrato (vibrato);
        std::vector<float> buf (256);
        const int blocks = (int) (4.0 * fs / 256.0);
        const auto t0 = std::chrono::steady_clock::now();
        const int line[] = { 28, 35, 40, 33, 45, 40, 43, 38 };
        for (int b = 0; b < blocks; ++b)
        {
            if (play && b % (int) (0.18 * fs / 256.0) == 0)
            {
                const int k = (b / (int) (0.18 * fs / 256.0)) % 8;
                e.noteOn (line[k], 0.8f);
                if (k % 2 == 1)
                    e.noteOn (86, 0.7f);
            }
            e.render (buf.data(), 256);
        }
        const double elapsed = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        return 100.0 * elapsed / 4.0;
    };
    EngineParams base;
    base.sympathetic = 0.0f;
    EngineParams full;
    full.pickups = { 1.0f, 1.0f, 1.0f, 1.0f, PiezoType::adjuster };
    full.preamp = { 3.0f, -2.0f, 500.0f, 2.0f, 0.5f };
    std::printf ("engine, silent: mic only, no sympathetic %.2f %%; all pickups + sympathetic + EQ/compression %.2f %%\n",
                 engineCost (base, false), engineCost (full, false));
    EngineParams slap = full;
    slap.articulation = Articulation::slap;
    std::printf ("engine, slap line with hand slaps (all pickups, sympathetic, preamp): %.2f %% of a core\n",
                 engineCost (slap, true));
    // Phase 5: vibrato re-configures the sounding strings every 64 samples.
    EngineParams vib = full;
    vib.vibratoDelay = 0.0f;
    vib.releaseMuteT60 = 2.0f;
    std::printf ("engine, pizz line: no vibrato %.2f %%, full vibrato %.2f %% of a core\n",
                 engineCost (vib, true, 0.0f), engineCost (vib, true, 1.0f));
    return 0;
}

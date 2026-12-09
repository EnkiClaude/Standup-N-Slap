// SPDX-License-Identifier: AGPL-3.0-only
// CPU benchmark of the string cores: % of one core per sounding string (target < 1 % at 48 kHz).
//   usage: ssn_bench [sampleRate]
#include "ssn/Denormals.h"
#include "ssn/HybridString.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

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
    return 0;
}

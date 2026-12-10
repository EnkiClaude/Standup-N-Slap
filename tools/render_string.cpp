// SPDX-License-Identifier: AGPL-3.0-only
// Renders one HybridString (no body) and writes raw float32 frames [bridge_v, bridge_h, contact]
// for cross-checking against the Python prototypes (research/prototypes/crosscheck_cpp.py).
//   usage: ssn_render_string out.f32 string(0-3) semitones material(steel|synthetic|gut)
//          position width releaseTime ampH ampV sampleRate seconds actionScale
#include "ssn/Denormals.h"
#include "ssn/HybridString.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

int main (int argc, char** argv)
{
    if (argc < 13)
    {
        std::puts ("usage: ssn_render_string out.f32 string semitones material position width releaseTime ampH ampV fs seconds actionScale");
        return 1;
    }
    using namespace ssn;
    ScopedFlushDenormals ftz;
    StringSetup s;
    s.stringIndex = std::atoi (argv[2]);
    s.semitones = (float) std::atof (argv[3]);
    s.material = &getMaterial (std::strcmp (argv[4], "gut") == 0 ? MaterialId::gut
                               : std::strcmp (argv[4], "synthetic") == 0 ? MaterialId::synthetic
                                                                         : MaterialId::steel);
    s.fingerDamping = 0.0f;  // the prototypes have no stopping-finger loss …
    s.contactDamping = 0.0f; // … and a lossless barrier
    s.actionScale = (float) std::atof (argv[12]);
    PluckParams p;
    p.position = (float) std::atof (argv[5]);
    p.width = (float) std::atof (argv[6]);
    p.releaseTime = (float) std::atof (argv[7]);
    const float ah = (float) std::atof (argv[8]), av = (float) std::atof (argv[9]);
    p.amplitude = std::sqrt (ah * ah + av * av);
    p.verticalFraction = p.amplitude > 0.0f ? av / p.amplitude : 0.0f;
    p.retain = 0.0f;
    const double fs = std::atof (argv[10]);
    const int n = (int) (std::atof (argv[11]) * fs);

    HybridString h;
    h.setStop (s, 0.0f);
    h.prepare (fs);
    h.setLevelOfDetail (false);
    h.pluck (p, 1.0f);
    FILE* f = std::fopen (argv[1], "wb");
    if (f == nullptr) { std::perror (argv[1]); return 1; }
    for (int i = 0; i < n; ++i)
    {
        h.tick();
        const float frame[3] = { h.vertical().bridgeForce(), h.horizontal().bridgeForce(), h.contactForce() };
        std::fwrite (frame, sizeof (float), 3, f);
    }
    std::fclose (f);
    return 0;
}

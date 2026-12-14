// SPDX-License-Identifier: AGPL-3.0-only
// Randomised soak test of the whole engine: random notes, techniques, hand slaps, slides and
// parameter changes across sample rates; every output sample must be finite and bounded.
//   usage: ssn_soak [parameterSets=2000] [seed=1]
#include "ssn/BassEngine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

int main (int argc, char** argv)
{
    const int sets = argc > 1 ? std::atoi (argv[1]) : 2000;
    const unsigned seed = argc > 2 ? (unsigned) std::atoi (argv[2]) : 1u;
    std::mt19937 rng (seed);
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0 };
    std::vector<float> buf (512), mic (512), piezo (512), mag (512), fb (512);
    double worstPeak = 0.0;
    float limit = 0.2f;
    long long samples = 0;
    int failures = 0;

    for (int set = 0; set < sets; ++set)
    {
        const double fs = rates[rng() % 4];
        ssn::BassEngine e;
        e.prepare (fs);
        for (int change = 0; change < 6; ++change)
        {
            ssn::EngineParams p;
            p.mode = u (rng) < 0.1f ? ssn::EngineMode::eco : ssn::EngineMode::standard;
            p.material = (ssn::MaterialId) (rng() % 3);
            p.articulation = (ssn::Articulation) (rng() % (int) ssn::Articulation::count);
            p.exciter.pluckPosition = 0.15f + 0.45f * u (rng);
            p.exciter.fingerWidth = 0.005f + 0.115f * u (rng);
            p.exciter.releaseTime = 0.0005f + 0.0115f * u (rng);
            p.exciter.pluckAngle = u (rng);
            p.exciter.pullHeight = 0.4f + 1.2f * u (rng);
            p.actionScale = 1.5f * u (rng);
            p.clickBrightness = 0.25f + 3.75f * u (rng);
            p.fingerDamping = 20.0f * u (rng);
            p.glideTime = 0.3f * u (rng);
            p.releaseMuteT60 = 0.03f + 2.0f * u (rng);
            p.neckLevel = 4.0f * u (rng);
            p.handSlapLevel = 4.0f * u (rng);
            p.handSlapMute = u (rng);
            p.ghostThreshold = 0.5f * u (rng);
            p.a4Hz = 415.0f + 51.0f * u (rng);
            // Phase 4: body, pickups, preamp
            p.floorDb = -6.0f + 15.0f * u (rng);
            p.sympathetic = 4.0f * u (rng);
            auto lvl = [&] { return u (rng) < 0.3f ? 0.0f : 4.0f * u (rng); };
            p.pickups.mic = lvl();
            p.pickups.piezo = lvl();
            p.pickups.piezoType = (ssn::PiezoType) (rng() % 3);
            p.pickups.magnetic = lvl();
            p.pickups.fingerboard = lvl();
            p.preamp.lowDb = -12.0f + 24.0f * u (rng);
            p.preamp.midDb = -12.0f + 24.0f * u (rng);
            p.preamp.midHz = 100.0f + 2900.0f * u (rng);
            p.preamp.highDb = -12.0f + 24.0f * u (rng);
            p.preamp.compression = u (rng);
            // Phase 5: performance
            p.allocation = (ssn::AllocationPolicy) (rng() % 3);
            p.legatoStyle = (ssn::LegatoStyle) (rng() % 3);
            p.hammerMaxInterval = 5.0f * u (rng);
            p.vibratoRate = 3.5f + 3.5f * u (rng);
            p.vibratoDepth = 50.0f * u (rng);
            p.vibratoDelay = u (rng);
            p.scoopSemitones = 0.5f + 4.5f * u (rng);
            p.scoopTime = 0.03f + 0.27f * u (rng);
            p.fallSemitones = 1.0f + 11.0f * u (rng);
            p.fallTime = 0.1f + 0.9f * u (rng);
            p.slideNoise = 4.0f * u (rng);
            p.hammerNoise = 4.0f * u (rng);
            p.releaseNoise = 4.0f * u (rng);
            p.followThrough = u (rng);
            // The output's soft ceiling maps even ±inf to ±1: render at −40 dB so a runaway
            // still shows (worst peak is reported ×100, i.e. at 0 dB output gain).
            p.outputGain = 0.01f;
            e.setParams (p);
            // Legitimate headroom: the old bound (20 at unity) × the blend sum × EQ boost × make-up.
            const float blend = std::max (1.0f, p.pickups.mic + p.pickups.piezo + p.pickups.magnetic + p.pickups.fingerboard);
            const float eqMax = std::max ({ 0.0f, p.preamp.lowDb, p.preamp.midDb, p.preamp.highDb });
            limit = 0.2f * blend * std::pow (10.0f, (eqMax + 6.0f * p.preamp.compression) / 20.0f);
            for (int ev = 0; ev < 8; ++ev)
            {
                const float r = u (rng);
                const float vel = u (rng);
                if (r < 0.45f)
                    e.noteOn (28 + (int) (rng() % 40), vel);
                else if (r < 0.6f)
                {
                    ssn::NoteOptions o;
                    o.forcedString = (int) (rng() % 5) - 1;
                    o.scoop = u (rng) < 0.5f;
                    o.position = u (rng) < 0.3f ? 0.15f + 0.45f * u (rng) : -1.0f;
                    o.bend = u (rng) < 0.2f ? -2.0f + 4.0f * u (rng) : 0.0f;
                    o.variation = { 0.95f + 0.1f * u (rng), 0.95f + 0.1f * u (rng), 0.95f + 0.1f * u (rng),
                                    0.95f + 0.1f * u (rng), 0.95f + 0.1f * u (rng), 0.95f + 0.1f * u (rng) };
                    e.noteOn (28 + (int) (rng() % 40), vel, o);
                    e.setPitchBend (u (rng) < 0.5f ? 0.0f : -12.0f + 24.0f * u (rng));
                    e.setVibrato (u (rng));
                    e.setStringBend ((int) (rng() % 4), -2.0f + 4.0f * u (rng));
                    e.setStringVibrato ((int) (rng() % 4), u (rng));
                }
                else if (r < 0.7f)
                    e.noteOn (12 + (int) (rng() % 5), 1.0f);
                else if (r < 0.85f)
                    e.noteOn (84 + (int) (rng() % 5), vel);
                else if (r < 0.97f)
                    e.noteOff (28 + (int) (rng() % 40), u (rng) < 0.3f);
                else
                    e.allNotesOff();
                const int blocks = 1 + (int) (rng() % 20);
                for (int b = 0; b < blocks; ++b)
                {
                    const int n = 1 + (int) (rng() % 512);
                    e.render (buf.data(), n, ssn::StemOutputs { mic.data(), piezo.data(), mag.data(), fb.data() });
                    samples += n;
                    for (int i = 0; i < n; ++i)
                    {
                        if (! std::isfinite (buf[(size_t) i]) || std::abs (buf[(size_t) i]) > limit
                            || ! std::isfinite (fb[(size_t) i]) || ! std::isfinite (mic[(size_t) i])
                            || ! std::isfinite (piezo[(size_t) i]) || ! std::isfinite (mag[(size_t) i]))
                        {
                            ++failures;
                            std::printf ("FAIL set %d fs %.0f: sample %g\n", set, fs, (double) buf[(size_t) i]);
                            break;
                        }
                        worstPeak = std::max (worstPeak, (double) (std::abs (buf[(size_t) i]) / limit));
                    }
                }
            }
        }
        if ((set + 1) % 200 == 0)
            std::printf ("%d sets, %.0f s of audio, worst peak %.2f of the allowed, failures %d\n", set + 1,
                         (double) samples / 48000.0, worstPeak, failures);
        std::fflush (stdout);
    }
    std::printf ("done: %d parameter sets x 6 changes, %lld samples, worst peak %.2f of the allowed, failures %d\n", sets, samples,
                 worstPeak, failures);
    return failures == 0 ? 0 : 1;
}

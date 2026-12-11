// SPDX-License-Identifier: AGPL-3.0-only
// Renders a Standard MIDI File through ssn::Performer (the plugin's performance layer) and
// writes a 24-bit mono WAV.
//   usage: ssn_render_midi in.mid out.wav [sampleRate] [blockSize|random]
// Environment overrides: SSN_GROOVE (off|single|double|triplet|swing), SSN_SWING (0.5–0.75),
//   SSN_GROOVE_VEL, SSN_HUMANISE (0–1), SSN_ALLOC (lowest|open|position), SSN_LEGATO
//   (slide|hammer|auto), SSN_MPE (1), SSN_CHANNEL_STRINGS (1), SSN_MATERIAL (steel|synthetic|gut),
//   SSN_ARTICULATION (pizz|thumb|slap|snap|ghost), SSN_VIBRATO (cents), SSN_FOLLOW (0–1).
// SSN_PRESET (factory preset name or 1-based index) and SSN_SET (id=value,id=value…, plugin
//   parameter IDs and plain values) go through the plugin's parameter mapping first; the other
//   overrides then apply on top.
// SSN_CHECK_BLOCKS=1 renders with block sizes 1, 64, 512 and random, and reports the largest
// difference from the 512-sample render (sample-accurate timing check).
#include "MidiFile.h"
#include "ssn/Parameters.h"
#include "ssn/Performer.h"
#include "ssn/Presets.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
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

const char* env (const char* name) { return std::getenv (name); }
bool envIs (const char* name, const char* v) { return env (name) != nullptr && std::strcmp (env (name), v) == 0; }

float outputGain = 1.0f;

void configure (ssn::EngineParams& ep, ssn::PerformerParams& pp)
{
    if (env ("SSN_PRESET") != nullptr || env ("SSN_SET") != nullptr)
    {
        auto values = ssn::params::defaults();
        if (const char* name = env ("SSN_PRESET"))
        {
            const auto bank = ssn::presets::factory();
            const int index = std::atoi (name);
            bool found = false;
            for (size_t i = 0; i < bank.size(); ++i)
                if (bank[i].name == name || index == (int) i + 1)
                {
                    values = ssn::presets::values (bank[i]);
                    std::fprintf (stderr, "preset: %.*s\n", (int) bank[i].name.size(), bank[i].name.data());
                    found = true;
                }
            if (! found)
            {
                std::fprintf (stderr, "unknown preset '%s'\n", name);
                std::exit (1);
            }
        }
        if (const char* set = env ("SSN_SET"))
        {
            std::string list (set);
            size_t pos = 0;
            while (pos < list.size())
            {
                const size_t end = std::min (list.find (',', pos), list.size());
                const auto item = list.substr (pos, end - pos);
                const auto eq = item.find ('=');
                const int i = eq == std::string::npos ? -1 : ssn::params::indexOf (item.substr (0, eq));
                if (i < 0)
                {
                    std::fprintf (stderr, "unknown parameter in SSN_SET: '%s'\n", item.c_str());
                    std::exit (1);
                }
                values[(size_t) i] = ssn::params::sanitise (i, (float) std::atof (item.c_str() + eq + 1));
                pos = end + 1;
            }
        }
        ssn::params::apply (values, ep, pp);
        outputGain = ssn::params::outputGainLinear (values);
    }

    using namespace ssn;
    if (envIs ("SSN_GROOVE", "single")) pp.groove = GrooveMode::single;
    if (envIs ("SSN_GROOVE", "double")) pp.groove = GrooveMode::doubled;
    if (envIs ("SSN_GROOVE", "triplet")) pp.groove = GrooveMode::triplet;
    if (envIs ("SSN_GROOVE", "swing")) pp.groove = GrooveMode::swing;
    if (env ("SSN_SWING")) pp.grooveSwing = (float) std::atof (env ("SSN_SWING"));
    if (env ("SSN_GROOVE_VEL")) pp.grooveVelocity = (float) std::atof (env ("SSN_GROOVE_VEL"));
    if (env ("SSN_HUMANISE")) pp.humanise = (float) std::atof (env ("SSN_HUMANISE"));
    if (envIs ("SSN_ALLOC", "open")) ep.allocation = AllocationPolicy::preferOpen;
    if (envIs ("SSN_ALLOC", "position")) ep.allocation = AllocationPolicy::stayInPosition;
    if (envIs ("SSN_LEGATO", "slide")) ep.legatoStyle = LegatoStyle::slide;
    if (envIs ("SSN_LEGATO", "hammer")) ep.legatoStyle = LegatoStyle::hammer;
    if (envIs ("SSN_MPE", "1")) pp.mpe = true;
    if (envIs ("SSN_CHANNEL_STRINGS", "1")) pp.stringSelect = StringSelect::channel;
    if (envIs ("SSN_MATERIAL", "synthetic")) ep.material = MaterialId::synthetic;
    if (envIs ("SSN_MATERIAL", "gut")) ep.material = MaterialId::gut;
    const char* arts[] = { "pizz", "thumb", "slap", "snap", "ghost" };
    for (int i = 0; i < 5; ++i)
        if (envIs ("SSN_ARTICULATION", arts[i])) ep.articulation = (Articulation) i;
    if (env ("SSN_VIBRATO")) ep.vibratoDepth = (float) std::atof (env ("SSN_VIBRATO"));
    if (env ("SSN_FOLLOW")) ep.followThrough = (float) std::atof (env ("SSN_FOLLOW"));
}

/** blockSize 0 = random sizes 1…1024 (fixed seed). */
std::vector<float> render (const ssn::smf::File& midi, int fs, int blockSize)
{
    ssn::EngineParams ep;
    ssn::PerformerParams pp;
    configure (ep, pp);
    auto perf = std::make_unique<ssn::Performer>();
    perf->setParams (ep, pp);
    perf->prepare (fs);

    const auto total = (int64_t) ((midi.lengthSeconds + 3.0) * fs);
    std::vector<float> out ((size_t) total);
    std::vector<ssn::PerformanceEvent> block;
    size_t next = 0;
    uint32_t seed = 12345u;
    for (int64_t pos = 0; pos < total;)
    {
        int n = blockSize;
        if (n <= 0)
        {
            seed = seed * 1664525u + 1013904223u;
            n = 1 + (int) ((seed >> 8) % 1024u);
        }
        n = (int) std::min<int64_t> (n, total - pos);
        block.clear();
        while (next < midi.events.size())
        {
            const auto t = (int64_t) std::llround (midi.events[next].seconds * fs);
            if (t >= pos + n)
                break;
            const auto& e = midi.events[next];
            block.push_back (ssn::PerformanceEvent::midi ((int) (t - pos), e.status, e.data1, e.data2));
            ++next;
        }
        ssn::Transport tr;
        tr.valid = true;
        tr.bpm = midi.bpm;
        tr.ppq = (double) pos / fs * midi.bpm / 60.0;
        tr.timeSigNumerator = midi.timeSigNumerator;
        tr.timeSigDenominator = midi.timeSigDenominator;
        perf->setTransport (tr);
        perf->render (out.data() + pos, n, block.data(), (int) block.size());
        pos += n;
    }
    for (auto& v : out)
        v *= outputGain;
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::fprintf (stderr, "usage: ssn_render_midi in.mid out.wav [sampleRate] [blockSize|random]\n");
        return 2;
    }
    const auto midi = ssn::smf::read (argv[1]);
    if (! midi.ok)
    {
        std::fprintf (stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    const int fs = argc > 3 ? std::atoi (argv[3]) : 48000;
    const int blockSize = argc > 4 ? (std::strcmp (argv[4], "random") == 0 ? 0 : std::atoi (argv[4])) : 512;

    const auto out = render (midi, fs, blockSize);
    double peak = 0.0, sum = 0.0;
    for (float v : out)
    {
        peak = std::fmax (peak, std::fabs ((double) v));
        sum += (double) v * v;
    }
    std::printf ("%s: %zu events, %.2f s, %.1f bpm, peak %.1f dBFS, rms %.1f dBFS\n", argv[1], midi.events.size(),
                 (double) out.size() / fs, midi.bpm, 20.0 * std::log10 (peak + 1e-12),
                 10.0 * std::log10 (sum / (double) out.size() + 1e-24));
    writeWav24 (argv[2], out, fs);

    if (envIs ("SSN_CHECK_BLOCKS", "1"))
    {
        int worst = 0;
        for (int bs : { 1, 64, 0 })
        {
            const auto other = render (midi, fs, bs);
            double d = 0.0;
            for (size_t i = 0; i < out.size(); ++i)
                d = std::fmax (d, std::fabs ((double) out[i] - other[i]));
            std::printf ("  block %-6s max |diff| vs 512: %.3g\n", bs == 0 ? "random" : std::to_string (bs).c_str(), d);
            worst |= d > 0.0 ? 1 : 0;
        }
        return worst;
    }
    return 0;
}

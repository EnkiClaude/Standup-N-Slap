// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
// Minimal Standard MIDI File (format 0/1, PPQ division) reader for the offline tools and
// tests: channel messages merged from all tracks, in seconds through the tempo map.

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace ssn::smf
{
struct Event
{
    double seconds = 0.0;
    uint8_t status = 0, data1 = 0, data2 = 0;
};

struct File
{
    std::vector<Event> events;
    double bpm = 120.0;          ///< first tempo
    int timeSigNumerator = 4, timeSigDenominator = 4;
    double lengthSeconds = 0.0;
    bool ok = false;
};

inline File read (const std::string& path)
{
    File out;
    FILE* f = std::fopen (path.c_str(), "rb");
    if (f == nullptr)
        return out;
    std::vector<uint8_t> d;
    uint8_t buf[4096];
    size_t n;
    while ((n = std::fread (buf, 1, sizeof (buf), f)) > 0)
        d.insert (d.end(), buf, buf + n);
    std::fclose (f);

    size_t p = 0;
    auto u32 = [&] { uint32_t v = 0; for (int i = 0; i < 4 && p < d.size(); ++i) v = (v << 8) | d[p++]; return v; };
    auto u16 = [&] { uint32_t v = 0; for (int i = 0; i < 2 && p < d.size(); ++i) v = (v << 8) | d[p++]; return v; };
    auto vlq = [&] { uint32_t v = 0; while (p < d.size()) { const uint8_t b = d[p++]; v = (v << 7) | (b & 0x7F); if (! (b & 0x80)) break; } return v; };

    if (d.size() < 14 || std::string (d.begin(), d.begin() + 4) != "MThd")
        return out;
    p = 4;
    const uint32_t hlen = u32();
    u16(); // format
    const uint32_t ntracks = u16();
    const uint32_t division = u16();
    p = 8 + hlen;
    if (division & 0x8000)
        return out; // SMPTE division not supported

    struct Raw { uint64_t tick; uint32_t order; bool tempo; uint32_t usPerQ; Event e; };
    std::vector<Raw> raw;
    uint32_t order = 0;
    bool haveTempo = false, haveSig = false;
    for (uint32_t t = 0; t < ntracks && p + 8 <= d.size(); ++t)
    {
        if (std::string (d.begin() + (long) p, d.begin() + (long) p + 4) != "MTrk")
            break;
        p += 4;
        const size_t end = std::min (d.size(), p + 4 + (size_t) u32());
        uint64_t tick = 0;
        uint8_t running = 0;
        while (p < end)
        {
            tick += vlq();
            uint8_t st = d[p];
            if (st == 0xFF)
            {
                ++p;
                const uint8_t type = d[p++];
                const uint32_t len = vlq();
                if (type == 0x51 && len == 3)
                {
                    const uint32_t us = ((uint32_t) d[p] << 16) | ((uint32_t) d[p + 1] << 8) | d[p + 2];
                    raw.push_back ({ tick, order++, true, us, {} });
                    if (! haveTempo) { out.bpm = 60.0e6 / us; haveTempo = true; }
                }
                else if (type == 0x58 && len >= 2 && ! haveSig)
                {
                    out.timeSigNumerator = d[p];
                    out.timeSigDenominator = 1 << d[p + 1];
                    haveSig = true;
                }
                p += len;
                continue;
            }
            if (st == 0xF0 || st == 0xF7)
            {
                ++p;
                p += vlq();
                continue;
            }
            if (st & 0x80)
            {
                running = st;
                ++p;
            }
            else
                st = running;
            Event e;
            e.status = st;
            const int type = st & 0xF0;
            e.data1 = d[p++];
            if (type != 0xC0 && type != 0xD0)
                e.data2 = d[p++];
            raw.push_back ({ tick, order++, false, 0, e });
        }
        p = end;
    }
    std::stable_sort (raw.begin(), raw.end(), [] (const Raw& a, const Raw& b) {
        return a.tick != b.tick ? a.tick < b.tick : (a.tempo && ! b.tempo);
    });
    double usPerQ = 500000.0, sec = 0.0;
    uint64_t lastTick = 0;
    for (const auto& r : raw)
    {
        sec += (double) (r.tick - lastTick) * usPerQ * 1.0e-6 / division;
        lastTick = r.tick;
        if (r.tempo)
        {
            usPerQ = r.usPerQ;
            continue;
        }
        auto e = r.e;
        e.seconds = sec;
        out.events.push_back (e);
    }
    out.lengthSeconds = sec;
    out.ok = true;
    return out;
}
} // namespace ssn::smf

// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/Performer.h"

#include <algorithm>
#include <cmath>

namespace ssn
{
void Performer::prepare (double fs)
{
    sampleRate = fs;
    engine.prepare (fs);
    reset();
}

void Performer::reset() noexcept
{
    engine.reset();
    for (auto& q : queue)
        q.used = false;
    orderCounter = 0;
    rng = params.seed != 0 ? params.seed : 1u;
    scoopHeld = fallHeld = harmonicHeld = sustain = false;
    forcedString = -1;
    modWheel = channelPressure = 0.0f;
    channelBend.fill (0.0f);
    channelTimbre.fill (0.0f);
    channelTimbreSet.fill (false);
    channelNote.fill (-1);
    noteChannel.fill (0);
    transportTime = 0;
    noteDelay.fill (0);
    noteFalls.fill (false);
    sustained.fill (false);
    noteDown.fill (false);
    lastGrooveAnchor = -1000000;
    blockStart = 0;
    slaps = 0;
    lastSlap = -1;
}

void Performer::setParams (const EngineParams& ep, const PerformerParams& pp) noexcept
{
    const bool reseed = pp.seed != params.seed;
    engineParams = ep;
    params = pp;
    engine.setParams (ep);
    if (reseed)
        rng = params.seed != 0 ? params.seed : 1u;
}

int Performer::pendingEvents() const noexcept
{
    int n = 0;
    for (const auto& q : queue)
        n += q.used ? 1 : 0;
    return n;
}

float Performer::random() noexcept
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return (float) (rng >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

double Performer::samplesPerBeat() const noexcept
{
    const bool hostTempo = (transport.valid || transport.tempoKnown) && transport.bpm > 1.0;
    const double bpm = hostTempo ? transport.bpm : (double) params.fallbackBpm;
    return 60.0 / std::clamp (bpm, 20.0, 400.0) * sampleRate;
}

double Performer::ppqAt (int64_t time) const noexcept
{
    if (transport.valid)
        return transport.ppq + (double) (time - transportTime) / samplesPerBeat();
    return (double) time / samplesPerBeat();
}

void Performer::schedule (const Scheduled& s) noexcept
{
    for (auto& q : queue)
    {
        if (! q.used)
        {
            q = s;
            q.used = true;
            q.order = orderCounter++;
            return;
        }
    }
    // Queue full (pathological input): play it now rather than lose a note-off, and drop its
    // note-on if that is still waiting (it would start after its own note-off and hang).
    if (s.type == Type::noteOff)
    {
        if (auto* on = pendingNoteOn (s.note))
            on->used = false;
        dispatch (s);
    }
}

Performer::Scheduled* Performer::pendingNoteOn (int note) noexcept
{
    for (auto& q : queue)
        if (q.used && q.type == Type::noteOn && q.note == note)
            return &q;
    return nullptr;
}

void Performer::render (float* out, int numSamples, const PerformanceEvent* events, int numEvents,
                        const BassEngine::StemOutputs& stems) noexcept
{
    blockStart = engine.sampleTime();
    int pos = 0, ei = 0;
    for (;;)
    {
        const int64_t t = blockStart + pos;
        // Everything due now: scheduled events first (they were decided earlier), in order.
        for (;;)
        {
            Scheduled* due = nullptr;
            for (auto& q : queue)
                if (q.used && q.time <= t && (due == nullptr || q.time < due->time || (q.time == due->time && q.order < due->order)))
                    due = &q;
            if (due == nullptr)
                break;
            const auto s = *due;
            due->used = false;
            dispatch (s);
        }
        while (ei < numEvents && std::clamp (events[ei].time, 0, numSamples) <= pos)
        {
            handle (events[ei], t);
            ++ei;
        }
        if (pos >= numSamples)
            break;

        int next = numSamples;
        if (ei < numEvents)
            next = std::min (next, std::clamp (events[ei].time, pos, numSamples));
        for (const auto& q : queue)
            if (q.used)
                next = std::min<int64_t> (next, std::max<int64_t> (q.time - blockStart, pos + 1));
        if (next > pos)
        {
            engine.render (out + pos, next - pos, stems.advanced (pos));
            pos = next;
        }
    }
}

void Performer::handle (const PerformanceEvent& e, int64_t time) noexcept
{
    if (e.kind == PerformanceEvent::Kind::midi)
    {
        handleMidi (e, time);
        return;
    }
    // CLAP note expression. key −1 = every held note.
    for (int note = 0; note < 128; ++note)
    {
        if (e.key >= 0 && note != e.key)
            continue;
        if (e.channel >= 0 && noteChannel[(size_t) note] != e.channel)
            continue; // aimed at another channel's notes
        if (auto* on = pendingNoteOn (note))
        {
            // The note is still waiting out its humanise delay: it starts with the expression.
            if (e.expression == PerformanceEvent::Expression::tuning)
                on->options.bend = std::clamp (e.value, -24.0f, 24.0f);
            else if (e.expression != PerformanceEvent::Expression::brightness)
                on->vibrato = e.value;
            continue;
        }
        if (engine.stringOfNote (note) < 0)
            continue;
        switch (e.expression)
        {
            case PerformanceEvent::Expression::tuning:
                engine.setNoteBend (note, std::clamp (e.value, -24.0f, 24.0f));
                break;
            case PerformanceEvent::Expression::vibrato:
            case PerformanceEvent::Expression::pressure:
                engine.setNoteVibrato (note, e.value);
                break;
            case PerformanceEvent::Expression::brightness:
                break; // a plucked note's timbre is set at the pluck (see note-on)
        }
    }
    if (e.expression == PerformanceEvent::Expression::brightness && e.channel >= 0 && e.channel < 16)
    {
        channelTimbre[(size_t) e.channel] = std::clamp (e.value, 0.0f, 1.0f);
        channelTimbreSet[(size_t) e.channel] = true;
    }
}

void Performer::handleMidi (const PerformanceEvent& e, int64_t time) noexcept
{
    const int type = e.status & 0xF0, channel = e.status & 0x0F;
    const bool member = params.mpe && channel > 0;
    switch (type)
    {
        case 0x90:
            if (e.data2 > 0)
            {
                noteOn (channel, e.data1 & 0x7F, (float) e.data2 / 127.0f, time);
                break;
            }
            [[fallthrough]];
        case 0x80:
            noteOff (e.data1 & 0x7F, time);
            break;
        case 0xB0:
            controller (channel, e.data1 & 0x7F, e.data2 & 0x7F, time);
            break;
        case 0xC0:
            if (e.data1 < (int) Articulation::count)
                setArticulation (e.data1);
            break;
        case 0xE0:
        {
            const float v = (float) (((e.data2 & 0x7F) << 7) | (e.data1 & 0x7F)) / 8192.0f - 1.0f;
            if (member)
            {
                channelBend[(size_t) channel] = v * params.mpeBendRange;
                if (const int n = channelNote[(size_t) channel]; n >= 0)
                {
                    if (auto* on = pendingNoteOn (n))
                        on->options.bend = channelBend[(size_t) channel];
                    else
                        engine.setNoteBend (n, channelBend[(size_t) channel]);
                }
            }
            else
                engine.setPitchBend (v * params.bendRange);
            break;
        }
        case 0xD0:
            if (member)
            {
                if (const int n = channelNote[(size_t) channel]; n >= 0)
                {
                    if (auto* on = pendingNoteOn (n))
                        on->vibrato = (float) e.data1 / 127.0f;
                    else
                        engine.setNoteVibrato (n, (float) e.data1 / 127.0f);
                }
            }
            else
            {
                channelPressure = (float) e.data1 / 127.0f;
                applyVibrato();
            }
            break;
        case 0xA0:
            if (auto* on = pendingNoteOn (e.data1 & 0x7F))
                on->vibrato = (float) e.data2 / 127.0f;
            else
                engine.setNoteVibrato (e.data1 & 0x7F, (float) e.data2 / 127.0f);
            break;
        default:
            break;
    }
}

void Performer::applyVibrato() noexcept
{
    engine.setVibrato (std::max (modWheel, channelPressure));
}

void Performer::setArticulation (int index) noexcept
{
    engine.noteOn (midimap::keyswitchFor ((Articulation) std::clamp (index, 0, (int) Articulation::count - 1)), 1.0f);
}

void Performer::noteOn (int channel, int note, float velocity, int64_t time) noexcept
{
    if (midimap::keyswitchArticulation (note, engine.getParams().fiveString) >= 0)
    {
        engine.noteOn (note, velocity);
        return;
    }
    if (note == kScoopKey)
    {
        scoopHeld = true;
        return;
    }
    if (note == kFallKey)
    {
        fallHeld = true;
        return;
    }
    if (note == midimap::kHarmonicKey)
    {
        harmonicHeld = true;
        return;
    }
    if (note >= midimap::kKnockFirst && note <= midimap::kKnockLast)
    {
        engine.noteOn (note, velocity); // body knocks: percussion, not notes
        return;
    }
    if (note >= midimap::kHandSlapFirst && note <= midimap::kHandSlapLast)
    {
        // Explicit hand slaps override the generator.
        cancelGroove (time);
        engine.noteOn (note, velocity);
        ++slaps;
        lastSlap = time;
        return;
    }

    NoteOptions o;
    o.scoop = scoopHeld;
    o.harmonic = harmonicHeld;
    // The articulation now, not when a humanise delay runs out (a keyswitch may come between).
    o.articulation = (int) engine.currentArticulation();
    if (params.stringSelect == StringSelect::channel)
    {
        // Channels 1–5 (or 2–6 with MPE, channel 1 being the master) = E, A, D, G, low B.
        const int s = params.mpe ? channel - 1 : channel;
        if (s >= 0 && s < kNumStrings)
            o.forcedString = s;
    }
    if (o.forcedString < 0)
        o.forcedString = forcedString;
    if (params.mpe && channel > 0)
        o.bend = channelBend[(size_t) channel];
    if (channelTimbreSet[(size_t) channel])
        o.position = 0.6f - 0.45f * channelTimbre[(size_t) channel]; // brighter = nearer the bridge

    // Humaniser: small variations of the right hand (replaces round-robins) and a late timing.
    const float h = std::clamp (params.humanise, 0.0f, 1.0f);
    int delay = 0;
    if (h > 0.0f)
    {
        const float a = h * kHumaniseSpread;
        o.variation.position = 1.0f + a * random();
        o.variation.width = 1.0f + a * random();
        o.variation.release = 1.0f + a * random();
        o.variation.pull = 1.0f + a * random();
        o.variation.stiffness = 1.0f + a * random();
        o.variation.vibratoRate = 1.0f + a * random();
        delay = (int) std::lround (0.5f * (1.0f + random()) * h * kMaxHumaniseDelay * (float) sampleRate);
    }

    // MPE: the note now belongs to this channel only (another channel's late bend must not move it).
    for (auto& cn : channelNote)
        if (cn == note)
            cn = -1;
    channelNote[(size_t) channel] = note;
    // A repeated key: the previous note-off, still waiting out its delay, ends the old note
    // now instead of cutting the new one when it lands.
    for (auto& q : queue)
        if (q.used && q.type == Type::noteOff && q.note == note)
        {
            const auto off = q;
            q.used = false;
            if (auto* on = pendingNoteOn (note)) // pressed and released within its own delay:
                on->used = false;                // it never sounds
            dispatch (off);
        }
    // The same key pressed again (another MPE channel) before an earlier press has sounded:
    // the new press replaces it, so no note-on can land after this key's release.
    if (auto* on = pendingNoteOn (note))
        on->used = false;
    noteDown[(size_t) note] = true;
    noteChannel[(size_t) note] = (int8_t) channel;
    sustained[(size_t) note] = false;
    noteDelay[(size_t) note] = delay;
    noteFalls[(size_t) note] = fallHeld;

    if (params.groove != GrooveMode::off)
    {
        // A double stop shares its slaps with the first note.
        const auto window = (int64_t) (engineParams.chordWindow * sampleRate);
        if (time - lastGrooveAnchor > window)
        {
            cancelGroove (time);
            scheduleGroove (velocity, time + delay);
            lastGrooveAnchor = time;
        }
    }

    if (delay > 0)
    {
        Scheduled s;
        s.time = time + delay;
        s.type = Type::noteOn;
        s.note = note;
        s.velocity = velocity;
        s.options = o;
        schedule (s);
    }
    else
        engine.noteOn (note, velocity, o);
}

void Performer::noteOff (int note, int64_t time) noexcept
{
    if (note == kScoopKey)
    {
        scoopHeld = false;
        return;
    }
    if (note == kFallKey)
    {
        fallHeld = false;
        return;
    }
    if (note == midimap::kHarmonicKey)
    {
        harmonicHeld = false;
        return;
    }
    // Only a note that was started as a note is released: keyswitches, hand slaps and knocks
    // never set noteDown. This also holds if Five Strings changed while B0 was held.
    if (! noteDown[(size_t) note])
        return;
    noteDown[(size_t) note] = false;
    if (sustain)
    {
        sustained[(size_t) note] = true;
        return;
    }
    Scheduled s;
    s.time = time + noteDelay[(size_t) note];
    s.type = Type::noteOff;
    s.note = note;
    s.fall = noteFalls[(size_t) note] || fallHeld;
    if (s.time <= time)
        dispatch (s);
    else
        schedule (s);
}

void Performer::controller (int channel, int cc, int value, int64_t time) noexcept
{
    const float v = (float) value / 127.0f;
    switch (cc)
    {
        case 1:
            modWheel = v;
            applyVibrato();
            break;
        case 2:  // breath
        case 11: // expression
            engine.setBowExpression (v);
            break;
        case kCcStringSelect:
            forcedString = value >= 1 && value <= kNumStrings ? value - 1 : -1;
            break;
        case kCcArticulation:
            setArticulation (value * (int) Articulation::count / 128);
            break;
        case 64:
        {
            const bool down = value >= 64;
            if (sustain && ! down)
            {
                sustain = false;
                for (int n = 0; n < 128; ++n)
                {
                    if (sustained[(size_t) n])
                    {
                        sustained[(size_t) n] = false;
                        noteDown[(size_t) n] = true;
                        noteOff (n, time);
                    }
                }
            }
            sustain = down;
            break;
        }
        case kCcTimbre:
            channelTimbre[(size_t) channel] = v;
            channelTimbreSet[(size_t) channel] = true;
            break;
        case 121: // reset all controllers (RP-015)
        {
            // On an MPE member channel only that channel's note is reset; elsewhere everything,
            // the sustain pedal included.
            const bool member = params.mpe && channel > 0;
            auto resetChannel = [this] (int ch) {
                channelBend[(size_t) ch] = 0.0f;
                channelTimbreSet[(size_t) ch] = false;
                if (const int n = channelNote[(size_t) ch]; n >= 0)
                {
                    engine.setNoteBend (n, 0.0f);
                    if (auto* on = pendingNoteOn (n))
                        on->options.bend = 0.0f;
                }
            };
            if (member)
            {
                resetChannel (channel);
                break;
            }
            controller (channel, 64, 0, time);
            modWheel = channelPressure = 0.0f;
            applyVibrato();
            engine.setBowExpression (1.0f);
            engine.setPitchBend (0.0f);
            for (int ch = 0; ch < 16; ++ch)
                resetChannel (ch);
            forcedString = -1;
            break;
        }
        case 120:
        case 123:
            allOff();
            break;
        default:
            break;
    }
}

void Performer::allOff() noexcept
{
    for (auto& q : queue)
        q.used = false;
    sustained.fill (false);
    noteDown.fill (false);
    sustain = false;
    scoopHeld = fallHeld = harmonicHeld = false; // their key-ups may never come
    channelNote.fill (-1);
    engine.allNotesOff();
}

void Performer::cancelGroove (int64_t after) noexcept
{
    for (auto& q : queue)
        if (q.used && q.groove && q.time >= after)
            q.used = false;
}

void Performer::scheduleGroove (float velocity, int64_t t0) noexcept
{
    const double cell = samplesPerBeat() * std::clamp ((double) params.grooveRate, 0.125, 4.0);
    const float swing = std::clamp (params.grooveSwing, 0.5f, 0.75f);
    struct Hit { float at, level; };
    Hit hits[2] {};
    int count = 0;
    switch (params.groove)
    {
        case GrooveMode::single:  hits[0] = { swing, 1.0f }; count = 1; break;
        case GrooveMode::doubled: hits[0] = { swing, 1.0f }; hits[1] = { swing + 0.5f * (1.0f - swing), 0.8f }; count = 2; break;
        case GrooveMode::triplet: hits[0] = { 1.0f / 3.0f, 1.0f }; hits[1] = { 2.0f / 3.0f, 0.9f }; count = 2; break;
        case GrooveMode::swing:   hits[0] = { 1.0f / 3.0f, 0.45f }; hits[1] = { 2.0f / 3.0f, 1.0f }; count = 2; break;
        case GrooveMode::off:
        case GrooveMode::count:   break;
    }
    const auto jitter = (double) params.grooveTiming * sampleRate;
    for (int i = 0; i < count; ++i)
    {
        Scheduled s;
        s.type = Type::slap;
        s.groove = true;
        s.time = t0 + (int64_t) std::llround (hits[i].at * cell + jitter * (double) random());
        s.time = std::max (s.time, t0 + 1);
        float vel = velocity * params.grooveVelocity * hits[i].level;
        if (params.grooveAccent)
        {
            // Backbeat: slaps on the even beats of the bar (2 and 4 in 4/4), by the beat they
            // fall in, counted from the bar start (from ppq 0 if the host gives none).
            const double beatLength = 4.0 / (double) std::max (1, transport.timeSigDenominator);
            const double barLength = beatLength * (double) std::max (1, transport.timeSigNumerator);
            // (The host's bar start only goes with the host's clock, i.e. while it plays.)
            const double barStart = transport.valid && transport.barKnown ? transport.barStartPpq : 0.0;
            const double inBar = ppqAt (s.time) - barStart + 1.0e-6;
            const double pos = inBar - barLength * std::floor (inBar / barLength); // ≥ 0, also in a count-in
            const auto beat = (int64_t) std::floor (pos / beatLength) % std::max (1, transport.timeSigNumerator);
            if (beat % 2 == 1)
                vel *= 1.25f;
        }
        s.velocity = std::clamp (vel, 0.0f, 1.0f);
        s.part = params.grooveAlternate && i % 2 == 1 ? HandPart::fingers : HandPart::palm;
        schedule (s);
    }
}

void Performer::dispatch (const Scheduled& s) noexcept
{
    switch (s.type)
    {
        case Type::noteOn:
            engine.noteOn (s.note, s.velocity, s.options);
            if (s.vibrato >= 0.0f)
                engine.setNoteVibrato (s.note, s.vibrato);
            break;
        case Type::noteOff: engine.noteOff (s.note, s.fall); break;
        case Type::slap:
            engine.handSlap (s.part, s.velocity);
            ++slaps;
            lastSlap = engine.sampleTime();
            break;
    }
}
} // namespace ssn

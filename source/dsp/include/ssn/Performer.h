// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BassEngine.h"

#include <array>
#include <cstdint>

namespace ssn
{
/** Automatic hand slaps around played notes (docs/PLAN.md §4.3). */
enum class GrooveMode
{
    off = 0,
    single,   ///< one slap on the (swung) off-beat
    doubled,  ///< two slaps: the off-beat and the last sixteenth
    triplet,  ///< two slaps on the triplets
    swing,    ///< a light grace slap on the first triplet, the main slap on the last
    count
};

/** How notes pick their string besides the allocation policy. */
enum class StringSelect
{
    allocator = 0, ///< the engine's policy (CC20 can still force a string)
    channel,       ///< MIDI channel 1–4 or 2–5 (MPE) = string E, A, D, G (guitar-style controllers)
    count
};

struct PerformerParams
{
    GrooveMode groove   = GrooveMode::off;
    float grooveRate    = 1.0f;   ///< beats per groove cell (1 = quarter note, 0.5 = eighth)
    float grooveSwing   = 0.5f;   ///< 0.5 straight … 0.75 hard swing: where the off-beat slap falls
    float grooveVelocity= 0.8f;   ///< slap velocity relative to the note
    float grooveTiming  = 0.004f; ///< s, ± random timing of generated slaps
    bool grooveAccent   = true;   ///< accent slaps on beats 2 and 4
    bool grooveAlternate= true;   ///< alternate palm / fingers
    float fallbackBpm   = 120.0f; ///< when the host has no tempo

    float humanise      = 0.3f;   ///< 0..1: ±5 % × amount on the right-hand variables, timing up to 6 ms × amount
    uint32_t seed       = 0x5eed1234u;

    float bendRange     = 2.0f;   ///< semitones (non-MPE pitch bend, MPE master channel)
    bool mpe            = false;  ///< MPE lower zone: member channels carry per-note bend / pressure / timbre
    float mpeBendRange  = 48.0f;  ///< semitones on member channels
    StringSelect stringSelect = StringSelect::allocator;
};

/** One timestamped input event: a MIDI message (up to 3 bytes) or a CLAP note expression. */
struct PerformanceEvent
{
    enum class Kind : uint8_t { midi, expression };
    enum class Expression : uint8_t { tuning, vibrato, pressure, brightness };

    int time = 0; ///< sample offset in the block
    Kind kind = Kind::midi;
    uint8_t status = 0, data1 = 0, data2 = 0;
    // Note expression: key / channel −1 = every note
    Expression expression = Expression::tuning;
    int16_t key = -1, channel = -1;
    float value = 0.0f;

    static PerformanceEvent midi (int time, uint8_t status, uint8_t d1, uint8_t d2 = 0) noexcept
    {
        PerformanceEvent e;
        e.time = time;
        e.status = status;
        e.data1 = d1;
        e.data2 = d2;
        return e;
    }
};

/** Host transport at the start of a block. */
struct Transport
{
    bool valid = false;   ///< playing, with tempo and position known
    bool tempoKnown = false; ///< bpm is the host's (also when stopped)
    double bpm = 120.0;
    double ppq = 0.0;     ///< quarter notes at the first sample of the block
    double barStartPpq = 0.0; ///< quarter notes at the start of the current bar (if barKnown)
    bool barKnown = false;
    int timeSigNumerator = 4, timeSigDenominator = 4;
};

/** The performance layer (docs/design/performance.md): MIDI / MPE / note-expression mapping,
    the Slap Groove generator and the humaniser in front of the BassEngine, with its own
    sample-accurate scheduler. Output does not depend on how the host splits blocks. */
class Performer
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const EngineParams& engineParams, const PerformerParams& performerParams) noexcept;
    /** Before rendering a host block: t.ppq is at the engine's current sample time (later
        batches of the same block measure from there). */
    void setTransport (const Transport& t) noexcept
    {
        transport = t;
        transportTime = engine.sampleTime();
    }

    /** Renders numSamples, applying events (sorted by time) at their sample positions. */
    void render (float* out, int numSamples, const PerformanceEvent* events, int numEvents,
                 const BassEngine::StemOutputs& stems = {}) noexcept;

    BassEngine& getEngine() noexcept { return engine; }
    const PerformerParams& getParams() const noexcept { return params; }
    int pendingEvents() const noexcept;
    /** Generated and explicit slaps dispatched so far, and the time of the last (for tests). */
    int slapCount() const noexcept { return slaps; }
    int64_t lastSlapTime() const noexcept { return lastSlap; }

    /** MIDI controllers (docs/design/performance.md, README). */
    static constexpr int kScoopKey = 17;  ///< F0 held: scoop into the next notes
    static constexpr int kFallKey  = 18;  ///< F#0 held: notes released fall off
    static constexpr int kHarmonicKey = midimap::kHarmonicKey; ///< G#0 held: harmonics
    static constexpr int kCcStringSelect = 20;
    static constexpr int kCcArticulation = 32;
    static constexpr int kCcTimbre = 74;
    static constexpr float kMaxHumaniseDelay = 0.006f; ///< s at humanise = 1
    static constexpr float kHumaniseSpread = 0.05f;    ///< ± fraction at humanise = 1

private:
    enum class Type : uint8_t { noteOn, noteOff, slap };
    struct Scheduled
    {
        int64_t time = 0;
        uint32_t order = 0;
        Type type = Type::noteOn;
        bool used = false, groove = false, fall = false;
        int note = 0;
        float velocity = 0.0f;
        HandPart part = HandPart::palm;
        NoteOptions options;
        float vibrato = -1.0f; ///< note-on: per-note vibrato / pressure that arrived during the delay (−1 = none)
    };
    /** A note-on still waiting out its humanise delay, or nullptr. */
    Scheduled* pendingNoteOn (int note) noexcept;

    void handle (const PerformanceEvent& e, int64_t time) noexcept;
    void handleMidi (const PerformanceEvent& e, int64_t time) noexcept;
    void noteOn (int channel, int note, float velocity, int64_t time) noexcept;
    void noteOff (int note, int64_t time) noexcept;
    void controller (int channel, int cc, int value, int64_t time) noexcept;
    void setArticulation (int index) noexcept;
    void scheduleGroove (float velocity, int64_t time) noexcept;
    void cancelGroove (int64_t after) noexcept;
    void schedule (const Scheduled& s) noexcept;
    void dispatch (const Scheduled& s) noexcept;
    void allOff() noexcept;
    void applyVibrato() noexcept;
    double samplesPerBeat() const noexcept;
    double ppqAt (int64_t time) const noexcept;
    float random() noexcept; ///< uniform −1 … 1

    BassEngine engine;
    EngineParams engineParams;
    PerformerParams params;
    Transport transport;
    double sampleRate = 48000.0;
    int64_t blockStart = 0;
    int64_t transportTime = 0; ///< the engine time transport.ppq refers to
    std::array<int8_t, 128> noteChannel {}; ///< the channel each note was started on

    std::array<Scheduled, 128> queue {};
    uint32_t orderCounter = 0;
    uint32_t rng = 1;

    // Controller state
    bool scoopHeld = false, fallHeld = false, harmonicHeld = false, sustain = false;
    int forcedString = -1;
    float modWheel = 0.0f, channelPressure = 0.0f;
    std::array<float, 16> channelBend {}, channelTimbre {};
    std::array<bool, 16> channelTimbreSet {};
    std::array<int, 16> channelNote {};
    std::array<int, 128> noteDelay {};      ///< humanise delay of the sounding note (samples)
    std::array<bool, 128> noteFalls {}, sustained {}, noteDown {};
    int64_t lastGrooveAnchor = -1000000;
    int slaps = 0;
    int64_t lastSlap = -1;
};
} // namespace ssn

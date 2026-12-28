// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BodyModel.h"
#include "ssn/BowedWaveguide.h"
#include "ssn/Mic.h"
#include "ssn/Exciters.h"
#include "ssn/HandNoise.h"
#include "ssn/HybridString.h"
#include "ssn/Pickups.h"
#include "ssn/Preamp.h"
#include "ssn/StringAllocator.h"
#include "ssn/Sympathetic.h"
#include "ssn/Transients.h"
#include "ssn/Tuning.h"
#include "ssn/WaveguideString.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace ssn
{
enum class EngineMode { eco = 0, standard = 1 };

/** MIDI layout of the performance layer (docs/PLAN.md §4.2; scientific pitch names). */
namespace midimap
{
    inline constexpr int kKeyswitchFirst = 12; ///< C0 = Pizz, C#0 Thumb, D0 Slap, D#0 Snap, E0 Ghost
    inline constexpr int kKeyswitchLast  = 16;
    inline constexpr int kArcoKey        = 19; ///< G0 = Arco (F0 / F#0 are the scoop and fall-off keys)
    inline constexpr int kSpiccatoKey    = 21; ///< A0 = Spiccato, A#0 Tremolo, B0 Col legno (G#0: harmonics)
    inline constexpr int kColLegnoKey    = 23;
    /** B-1: col legno as well; the only col legno key on a five-string bass, where B0 is the
        open low B. */
    inline constexpr int kColLegnoAltKey = 11;

    /** The technique a keyswitch selects, or -1 if the note is not a keyswitch. */
    inline int keyswitchArticulation (int note, bool fiveString = false) noexcept
    {
        if (note == kColLegnoAltKey)
            return (int) Articulation::colLegno;
        if (fiveString && note == kColLegnoKey)
            return -1;
        if (note >= kKeyswitchFirst && note <= kKeyswitchLast)
            return note - kKeyswitchFirst;
        if (note == kArcoKey)
            return (int) Articulation::arco;
        if (note >= kSpiccatoKey && note <= kColLegnoKey)
            return (int) Articulation::spiccato + note - kSpiccatoKey;
        return -1;
    }
    /** The keyswitch note of a technique. */
    inline int keyswitchFor (Articulation a) noexcept
    {
        if (a == Articulation::arco)
            return kArcoKey;
        if (a == Articulation::colLegno)
            return kColLegnoAltKey; // works with four and five strings
        if (a >= Articulation::spiccato)
            return kSpiccatoKey + (int) a - (int) Articulation::spiccato;
        return kKeyswitchFirst + (int) a;
    }
    inline constexpr int kHarmonicKey    = 20; ///< G#0 held: notes play as harmonics (Performer)
    inline constexpr int kHandSlapFirst  = 84; ///< C6/C#6 palm, D6/D#6 fingers, E6 heel
    inline constexpr int kHandSlapLast   = 88;

    inline constexpr int kKnockFirst     = 89; ///< F6 knuckle on the top, F#6 palm thump, G6 fingertip on the ribs
    inline constexpr int kKnockLast      = 91;

    inline HandPart handPartForNote (int note) noexcept
    {
        return note <= 85 ? HandPart::palm : (note <= 87 ? HandPart::fingers : HandPart::heel);
    }
}

/** What a legato note (a new note on a string that is still held) does. */
enum class LegatoStyle
{
    slide = 0,  ///< the stopping finger slides (glideTime; 0 = re-pluck)
    hammer,     ///< hammer-on going up, pull-off going down
    autoStyle,  ///< hammer / pull-off up to hammerMaxInterval, slide beyond
    count
};

/** Small per-note variations (multipliers, 1 = none), from the humaniser. */
struct NoteVariation
{
    float position = 1.0f, width = 1.0f, release = 1.0f, pull = 1.0f, stiffness = 1.0f, vibratoRate = 1.0f;
};

/** Per-note choices made by the performance layer. */
struct NoteOptions
{
    int forcedString = -1;    ///< CC-selected / MPE channel string, -1 = allocator decides
    int articulation = -1;    ///< -1 = current articulation (keyswitch / parameter)
    bool scoop = false;       ///< start below the note and slide up into it
    float position = -1.0f;   ///< m from the bridge, overrides the pluck position (MPE timbre); < 0 = off
    float bend = 0.0f;        ///< initial per-note bend, semitones (MPE / note expression)
    bool harmonic = false;    ///< play the note as a harmonic (light left-hand touch)
    NoteVariation variation;
};

struct EngineParams
{
    EngineMode mode = EngineMode::standard;

    // Standard (physical) engine
    MaterialId material   = MaterialId::steel;
    Articulation articulation = Articulation::pizz; ///< default technique (keyswitches override)
    ExciterSettings exciter;
    float actionScale     = 0.8f;   ///< × medium action
    float clickBrightness = 1.0f;   ///< × collision stiffness
    float fingerDamping   = 5.0f;   ///< 1/s, stopping-finger loss
    float glideTime       = 0.06f;  ///< s, legato slides on the same string (0 = re-pluck)
    float releaseMuteT60  = 0.15f;  ///< s, decay once the note is released
    float neckLevel       = 1.0f;   ///< fingerboard/neck radiation (click) level, linear (1 = calibrated)
    float ghostThreshold  = 0.1f;   ///< velocities below this play ghost notes (pizz/thumb)
    float handSlapLevel   = 1.0f;   ///< clack residual level, linear
    float handSlapMute    = 1.0f;   ///< 0..1, how firmly the hand slap mutes the strings

    // Performance (Phase 5)
    AllocationPolicy allocation = AllocationPolicy::lowestPosition;
    LegatoStyle legatoStyle  = LegatoStyle::autoStyle;
    float hammerMaxInterval = 2.0f;  ///< semitones, auto legato style
    float chordWindow     = 0.03f;   ///< s, notes this close together are double stops
    float vibratoRate     = 5.0f;    ///< Hz
    float vibratoDepth    = 20.0f;   ///< cents at full mod wheel / pressure
    float vibratoDelay    = 0.25f;   ///< s after the note starts before vibrato fades in
    float scoopSemitones  = 2.0f;
    float scoopTime       = 0.1f;    ///< s
    float fallSemitones   = 5.0f;
    float fallTime        = 0.3f;    ///< s
    float slideNoise      = 1.0f;    ///< winding squeak level, linear (1 = calibrated)
    float hammerNoise     = 1.0f;    ///< finger-tap level of hammer-ons / pull-offs, linear
    float releaseNoise    = 1.0f;    ///< finger-lift noise level, linear
    float followThrough   = 0.5f;    ///< 0..1, rest stroke: the plucking finger lands on the next lower string

    // Arco (Phase 7, docs/design/arco.md)
    float bowPosition     = 0.12f;   ///< m from the bridge (contact point)
    float bowPressure     = 0.7f;    ///< bow force as a fraction of Schelleng's maximum for the stroke
    float bowAttack       = 0.15f;   ///< s, time for the bow to reach its speed at mezzo velocity
    float rosinNoise      = 0.075f;   ///< relative fluctuation of the friction while sliding
    float tremoloRate     = 10.0f;   ///< bow changes per second (tremolo)
    int ricochetBounces   = 0;       ///< spiccato: 0 = one stroke; 2…6 = a thrown bow bouncing that many times

    // Low-C extension (Phase 7): notes C1–D#1 play on the E string, stopped by the machine.
    // Ignored on a five-string bass (the low B plays those notes).
    bool lowExtension     = false;

    // Five strings (Phase 7): a low B string (B0, MIDI 23) below the E.
    bool fiveString       = false;

    /** String age: 0 = played-in (the fitted materials) … 1 = old, dead strings: the highs
        and the sustain decay faster, and the two polarisations beat a little more. */
    float stringAge       = 0.0f;

    // Harmonics (Phase 7)
    bool harmonics        = false;   ///< every note is played as a harmonic (as NoteOptions::harmonic)

    // Body, pickups and preamp (Phase 4)
    float floorDb         = 0.0f;   ///< end-pin / floor coupling, low shelf at 120 Hz
    float sympathetic     = 1.0f;   ///< sympathetic resonance of silent strings, linear (1 = calibrated)
    float bodyConstruction = 0.0f;  ///< 0 carved (as fitted) … 0.5 hybrid … 1 laminated (plywood) [Phase 6]
    MicSettings mic;                ///< microphone position and distance [Phase 6]
    PickupLevels pickups;           ///< blend; the magnetic level is also scaled by the material
    PreampSettings preamp;

    // Eco (waveguide) engine
    StringParams string;

    float a4Hz       = 440.0f;
    float outputGain = 1.0f; ///< linear
    bool softCeiling = true; ///< the soft ceiling at the output; off when the host applies its own after its gain
};

/** Optional per-pickup outputs (separate outputs). Each non-null buffer receives that
    pickup on its own: at unity level whatever its blend level, before the preamp, through
    the soft ceiling. Pickups whose buffer is null and whose level is 0 are not computed.
    With the Eco engine the mic stem is the Eco output and the others are silent. */
struct StemOutputs
{
    float* mic = nullptr;
    float* piezo = nullptr;
    float* magnetic = nullptr;
    float* fingerboard = nullptr;

    bool any() const noexcept { return mic != nullptr || piezo != nullptr || magnetic != nullptr || fingerboard != nullptr; }
    StemOutputs advanced (int n) const noexcept
    {
        auto at = [n] (float* p) { return p != nullptr ? p + n : nullptr; };
        return { at (mic), at (piezo), at (magnetic), at (fingerboard) };
    }
};


/** The instrument: four physical strings, each monophonic, with note→string allocation,
    right-hand techniques and hand slaps, then the body. Framework-agnostic so it can be
    unit-tested and used by offline tools. */
class BassEngine
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const EngineParams& p) noexcept;
    const EngineParams& getParams() const noexcept { return params; }

    /** velocity 0..1. Keyswitch and hand-slap notes are handled here too (see midimap). */
    void noteOn (int midiNote, float velocity) noexcept { noteOn (midiNote, velocity, NoteOptions {}); }
    void noteOn (int midiNote, float velocity, const NoteOptions& options) noexcept;
    /** fall: the stopping finger slides down the string before it lets go (fall-off). */
    void noteOff (int midiNote, bool fall = false) noexcept;
    void allNotesOff() noexcept;

    /** Pitch expression, smoothed per sample (Standard engine). Global bend applies to every
        sounding string, string/note bends to one string (MPE, CLAP note expressions). */
    void setPitchBend (float semitones) noexcept { globalBendTarget = semitones; }
    void setStringBend (int stringIndex, float semitones) noexcept;
    void setNoteBend (int midiNote, float semitones) noexcept;
    /** Vibrato amount 0..1 (mod wheel, aftertouch, pressure); the larger of global and string wins. */
    void setVibrato (float amount) noexcept { globalVibratoTarget = amount; }
    void setStringVibrato (int stringIndex, float amount) noexcept;
    void setNoteVibrato (int midiNote, float amount) noexcept;
    /** Bow dynamics 0..1 (CC11 expression / CC2 breath): scales the bow speed of every
        bowed string, smoothed. 1 (the default) leaves the note velocity in charge. */
    void setBowExpression (float amount) noexcept { bowExprTarget = std::clamp (amount, 0.0f, 1.0f); }
    /** Whether the bow is on the string (bowing or lifting). */
    bool isStringBowed (int stringIndex) const noexcept { return bows[(size_t) stringIndex].force > 0.0f; }
    /** Signed bow speed on the string (m/s; > 0 down bow) and its normal force (N). */
    float bowSpeed (int stringIndex) const noexcept { return bows[(size_t) stringIndex].speed; }
    float bowForce (int stringIndex) const noexcept { return bows[(size_t) stringIndex].force; }
    /** String holding midiNote, or -1. */
    int stringOfNote (int midiNote) const noexcept;

    /** Plays a hand slap on all strings (Standard engine). */
    void handSlap (HandPart part, float velocity) noexcept;

    /** Body knocks (Standard engine): 0 = knuckle on the top, 1 = palm thump on the upper
        bout, 2 = fingertip on the ribs. A short force on the body (it rings its modes and
        the open strings sympathetically) plus the contact noise. */
    enum class Knock { knuckle = 0, palm, fingertip };
    void bodyKnock (Knock kind, float velocity) noexcept;

    using StemOutputs = ssn::StemOutputs;

    /** Renders numSamples of mono output (the blend through the preamp), overwriting out,
        and the requested stems. */
    void render (float* out, int numSamples, const StemOutputs& stems = {}) noexcept;

    Articulation currentArticulation() const noexcept { return articulation; }
    int heldNoteOnString (int stringIndex) const noexcept { return heldNote[(size_t) stringIndex]; }

    // Visual taps for the UI (read on the audio thread after render, then published).
    /** Peak-hold level of the string's bridge drive (decays ~20 dB per 0.25 s), N. */
    float stringLevel (int stringIndex) const noexcept { return meter[(size_t) stringIndex]; }
    /** Sounding position of the string, semitones above the open string (stop + bends). */
    float stringSemitones (int stringIndex) const noexcept;
    /** Where a harmonic's light left-hand touch is, as a share of the scale from the nut;
        −1 when nothing touches the string (or in Eco, which has no touch). */
    float touchFromNut (int stringIndex) const noexcept
    {
        if (params.mode != EngineMode::standard || ! hybrid[(size_t) stringIndex].isTouched())
            return -1.0f;
        return 1.0f - hybrid[(size_t) stringIndex].touchPosition() / kScaleLength;
    }
    /** Counts hand slaps (palm or fingers) since prepare. */
    uint32_t handSlapCount() const noexcept { return handSlaps; }
    bool isStringActive (int stringIndex) const noexcept;
    HybridString& hybridString (int i) noexcept { return hybrid[(size_t) i]; }

    /** The next lower string, or -1 (E → low B when fitted). */
    int lowerString (int s) const noexcept
    {
        if (s == 0)
            return params.fiveString ? kLowBString : -1;
        return s == kLowBString ? -1 : s - 1;
    }
    BowedWaveguide& ecoBowedString (int i) noexcept { return ecoBowed[(size_t) i]; }
    /** Current expressive pitch offset of a string (bend + vibrato + scoop/fall), semitones. */
    float pitchOffset (int stringIndex) const noexcept { return hybrid[(size_t) stringIndex].getPitchOffset(); }
    int handPosition() const noexcept { return allocator.getHandPosition(); }
    /** Samples rendered since prepare/reset. */
    int64_t sampleTime() const noexcept { return now; }

    /** Output scale of the Standard engine (bridge newtons → full scale). Calibrated in
        Phase 4 so a pizz at velocity 0.8 peaks near −12 dBFS through the microphone with
        the default preamp (tests/test_Body.cpp). */
    static constexpr float kStandardGain = 0.055f;
    /** Magnetic sensitivity of each string material (steel, synthetic, gut) [est]. */
    static constexpr float kMagneticSensitivity[3] = { 1.0f, 0.12f, 0.03f };
    /** Output scale of the neck (click) path, kept apart from the body so that the click
        stays at −6 … −15 dB re note (slap) when the body gain changes. */
    static constexpr float kNeckScale = 0.035f;
    /** The click (neck path) is limited smoothly to this level (pre output gain), like a
        mic preamp would: its peaks sit 20+ dB above its RMS. */
    static constexpr float kClickCeiling = 0.5f;
    /** Clack residual scale at handSlapLevel = 1. */
    static constexpr float kClackGain = 0.25f;
    /** Left-hand noise scales at level 1 [est; set by ear against the note, docs/design/performance.md]. */
    static constexpr float kSqueakGain = 0.005f;
    /** Eco harmonics [est]: the pluck × this amplitude, with a wide (soft) contact for a
        nearly pure tone. */
    static constexpr float kEcoHarmonicAmplitude = 0.5f;
    static constexpr float kEcoHarmonicWidth = 36.0f;
    /** Eco col legno [est]: the pluck × this amplitude with a narrow contact. */
    static constexpr float kEcoStickAmplitude = 0.2f;
    static constexpr float kEcoStickWidth = 1.2f;
    /** Eco pluck → output, set so that switching engines keeps the level (pizz within about
        ±5 dB over the range), and the louder slap and snap [est]. */
    static constexpr float kEcoPluckGain = 0.063f;
    static constexpr float kEcoSlapFloor = 0.6f, kEcoSlapWeight = 1.6f, kEcoSnapWeight = 2.2f;
    static constexpr float kBurstGain = 0.02f;
    /** Bow speed at full velocity and expression, and the slowest stroke (m/s) [est: players
        bow at about 0.05–0.5 m/s; Schoonderwaldt 2009 for violin and viola]. */
    static constexpr float kMaxBowSpeed = 0.4f;
    static constexpr float kMinBowSpeed = 0.04f;
    /** Bow hair ribbon in contact (m) [est: the hair is ~12 mm wide and tilted]. */
    static constexpr float kBowWidth = 0.004f;
    /** The contact point follows the stopped length as (L / L_open)^kBowFollow [est]. */
    static constexpr float kBowFollow = 0.75f;
    /** Harmonics: resistance of the light touch as a multiple of the string's impedance
        T / c, its width (m), and how long a plucked harmonic keeps the finger on the
        string (s; a bowed one keeps it while the note is held) [est]. */
    /** Spiccato: bow attack (s) and how long the bow stays on the string (s, at velocity 0
        … 1: harder strokes are shorter and faster) [est]. */
    /** Below this pitch the bow accelerates more slowly, in proportion to the frequency
        (at most 4× slower): the attack spans a similar number of periods. Over 84 notes the
        open E and A settled in 0.21 s on average instead of 0.32 s (docs/design/arco.md). */
    /** String Age at 1 [est]: the corner of the HF decay law × 0.35 and the Eco brightness
        × 0.35, the sustain × 0.7, and 1.5 cents more polarisation split. */
    static constexpr float kAgeHighLoss = 0.65f;
    static constexpr float kAgeSustainLoss = 0.3f;
    static constexpr float kAgeBeatCents = 1.5f;
    static constexpr float kAttackRefHz = 60.0f;
    static constexpr float kSpiccatoAttack = 0.012f;
    static constexpr float kSpiccatoLongest = 0.14f, kSpiccatoShortest = 0.06f;
    /** Tremolo: attack of each stroke (s) and its speed relative to a sustained stroke. */
    /** Ricochet [est]: each bounce touches the string for kRicochetContact, the bow is in the
        air for kRicochetGap at first, and each gap is kRicochetDecay × the last (a bouncing
        stick speeds up, about 12–20 bounces per second) at kRicochetDecay × the force. */
    /** Sustain easing [est]: once the bow is up to speed its force eases to kSustainEase × the
        attack force over kEaseTime. Near the force limit the bowed string goes flat (G4 at
        0.7 × Fmax: −39 cents); easing halves the mean error of stopped notes (10 → 5 cents)
        (docs/design/arco.md §2a). It waits for Helmholtz motion (kSteadySlips slips in a row
        within kSteadySlipTolerance of the period), so it does not slow the attacks. */
    static constexpr float kSustainEase = 0.8f, kEaseTime = 0.25f;
    static constexpr int kSteadySlips = 4;
    static constexpr float kSteadySlipTolerance = 0.12f;
    static constexpr float kRicochetContact = 0.03f;
    static constexpr float kRicochetGap = 0.06f;
    static constexpr float kRicochetDecay = 0.85f;
    /** Tremolo strokes: a quick reversal, the full stroke speed and 1.2 × the bow pressure
        (at most Schelleng's maximum), and no slow start on low notes. Over 5 notes × 3
        materials × 2 velocities × 4 rates the time in clean Helmholtz motion went from 24 %
        to 42 % against 0.01 s, 0.6 × and 1 × (docs/design/arco.md §3a). */
    static constexpr float kTremoloAttack = 0.005f;
    static constexpr float kTremoloSpeed = 1.0f;
    static constexpr float kTremoloPressure = 1.2f;
    /** Col legno battuto: the stick (m wide) hits the string with a half-sine force
        (s; N at velocity 0 … 1) at the bow's contact point [est]. */
    static constexpr float kStickWidth = 0.008f;
    static constexpr float kStickContact = 0.0015f;
    static constexpr float kStickForceMin = 0.6f, kStickForceMax = 3.0f;
    /** Eco engine: bowed bridge force (N) → output, set so a bowed note sits as loud as the
        Eco pluck of the same velocity, as arco and pizz do in the Standard engine. */
    static constexpr float kEcoBowGain = 0.0045f;
    static constexpr float kTouchResistance = 1.5f;
    static constexpr float kTouchResistanceBowed = 6.0f; ///< a bowed harmonic needs a firmer touch [est]
    static constexpr float kTouchWidth = 0.008f;
    static constexpr float kTouchHold = 0.3f;
    /** Natural harmonics used (partial numbers, best first) and how far one may be from
        the note asked for (semitones): the 7th, 31 cents flat, is left out. */
    static constexpr int kHarmonicPartials[6] = { 2, 3, 4, 5, 6, 8 };
    static constexpr float kHarmonicTolerance = 0.15f;

    /** How a note is played as a harmonic: on which string (−1 = the allocator picks, for
        an artificial harmonic), the stopped note, the partial number and the touch point
        (m from the bridge). partial = 0: no harmonic is possible (the note is too low). */
    struct HarmonicPlan
    {
        int string = -1, stopNote = 0, partial = 0;
    };
    HarmonicPlan planHarmonic (int midiNote, int forcedString) const noexcept;
    /** Whether a string is being touched for a harmonic. */
    bool isStringTouched (int stringIndex) const noexcept { return hybrid[(size_t) stringIndex].isTouched(); }

private:
    StringSetup makeSetup (int stringIndex, int midiNote) const noexcept;
    void raiseMute (size_t s, float sigma) noexcept;
    void legatoMove (size_t s, int fromNote, int toNote, float velocity, const StringSetup& setup) noexcept;
    void updateExpression (size_t s) noexcept;
    void startBow (size_t s, float velocity, Articulation art) noexcept;
    void updateBow (size_t s) noexcept;

    /** Per-string expression state. */
    struct Expression
    {
        float bendTarget = 0.0f, bend = 0.0f;
        float vibTarget = 0.0f, vib = 0.0f;
        float scoop = 0.0f, scoopStep = 0.0f;  ///< semitones (≤ 0) moving up to 0
        float fall = 0.0f, fallStep = 0.0f, fallTarget = 0.0f; ///< semitones down
        bool falling = false;
        float lfoPhase = 0.0f, lfoRate = 1.0f;
        int64_t age = 0;                       ///< samples since the note started
        float slidePos = 0.0f, slideSpeed = 0.0f; ///< finger position from the nut (m), speed (m/s)
        float velocity = 0.0f;                 ///< of the last note
        int restIn = -1;                       ///< samples until the follow-through lands on the next string
        float restLevel = 0.0f;
    };

    /** Per-string bow state (arco). */
    struct Bow
    {
        bool held = false;           ///< a bowed note is held
        float dir = 1.0f;            ///< +1 down bow, −1 up bow
        float dyn = 0.0f;            ///< 0..1 from the note velocity
        float speed = 0.0f, force = 0.0f;
        float accel = 0.0f;          ///< per-sample speed step, as a share of the target speed
        float impedance = 3.0f;      ///< string Z = T / c (kg/s)
        float beta = 0.1f;           ///< bow position / sounding length
        int partial = 1;             ///< harmonic played (the touch leaves 1/partial of the length bowed)
        int strokeLeft = -1;         ///< spiccato: samples until the bow bounces off (−1 = sustained)
        int flipPeriod = 0, flipIn = 0; ///< tremolo: samples between bow changes, to the next one
        float speedScale = 1.0f;     ///< × the sustained bow speed (tremolo strokes are shorter)
        bool quickLift = false;      ///< spiccato: the bow leaves faster than at a note-off
        float ease = 1.0f;           ///< × the bow force: 1 at the attack, easing to kSustainEase
        bool wasStuck = true;        ///< the bow stuck to the string on the last sample
        int sinceSlip = 0;           ///< samples since the last slip
        int steadySlips = 0;         ///< consecutive slips one period apart (Helmholtz motion)
        float period = 0.0f;         ///< of the note at the last slip (samples)
        int bouncesLeft = 0;         ///< ricochet: bounces still to come
        int bounceIn = 0;            ///< ricochet: samples in the air until the next bounce
        float bounceGap = 0.0f;      ///< ricochet: the current time in the air (s)
        bool airborne() const noexcept { return bouncesLeft > 0 && bounceIn > 0; }
    };
    void cancelBounces (Bow& b) noexcept;
    /** Where the low extension's machine holds the E string (semitones, ≤ 0; 0 without it). */
    int extensionStop() const noexcept { return params.lowExtension && ! params.fiveString ? gateStop : 0; }
    float limitOutput (float x) const noexcept { return params.softCeiling ? Preamp::ceiling (x) : x; }
    float stringImpedance (size_t s) const noexcept;
    /** A slur keeps the stroke going: only into the same bowing (arco to arco, tremolo to
        tremolo), and not out of a spiccato or ricochet stroke. */
    static bool slurFits (const Bow& b, Articulation art) noexcept
    {
        return (art == Articulation::tremolo) == (b.flipPeriod > 0) && b.strokeLeft < 0 && b.bouncesLeft == 0;
    }

    struct Pulse
    {
        int pos = 0, length = 0, muteAt = -1;
        float peak = 0.0f, position = 0.3f, width = 0.08f, muteSigma = 0.0f;
        bool active = false;
    };

    std::array<WaveguideString, kNumStrings> eco;
    std::array<BowedWaveguide, kNumStrings> ecoBowed; ///< bowed notes in the Eco engine
    std::array<float, kNumStrings> ecoSemis {};       ///< Eco: stopped semitones of the last note
    std::array<HybridString, kNumStrings> hybrid;
    std::array<Pulse, kNumStrings> pulses;
    struct KnockPulse { int pos = 0, length = 0; float peak = 0.0f; } knock;
    std::array<Bow, kNumStrings> bows;
    float bowDir = -1.0f, bowExprTarget = 1.0f, bowExpr = 1.0f, bowForceCoef = 0.0f, bowLiftCoef = 0.0f, easeCoef = 0.0f;
    float bowBounceCoef = 0.0f;
    std::array<float, kNumStrings> muteSigma {};
    /** Where the extension machine stops the E string (semitones, ≤ 0; 0 = its E gate). */
    int gateStop = 0;
    /** Samples until the harmonic touch lifts (> 0), −1 while the note is held (bowed), 0 none. */
    std::array<float, kNumStrings> noteStiffness { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f }; ///< the note's contact-stiffness variation
    /** Samples until a plucked harmonic's touch lifts; kTouchSustained while a bowed harmonic is
        held, kTouchUntilBowLeaves after its note-off until the bow has left the string. */
    std::array<int, kNumStrings> touchHold {};
    static constexpr int kTouchSustained = -1, kTouchUntilBowLeaves = -2;
    std::array<bool, kNumStrings> harmonicHeld {}; ///< the held note is a harmonic (the string is open)
    int64_t strokeStartedAt = -1;                   ///< when the current bow stroke started (samples)
    unsigned strokeStrings = 0;                     ///< strings bowed in it (bit per string)
    /** A hand rests on the string (hand slap, all notes off): no sympathetic ringing until the next pluck. */
    std::array<bool, kNumStrings> handMuted {};
    BodyModel body;
    MicModel mic;
    SympatheticStrings sympathetic;
    Pickups pickups;
    Preamp preamp;
    HandSlapNoise clack;
    NoiseBursts bursts;
    std::array<SlideSqueak, kNumStrings> squeaks;
    std::array<Expression, kNumStrings> expr;
    std::array<int64_t, kNumStrings> heldSince {};
    StringAllocator allocator;
    float globalBendTarget = 0.0f, globalBend = 0.0f, globalVibratoTarget = 0.0f, globalVibrato = 0.0f;
    float bendCoef = 0.0f, vibCoef = 0.0f, speedCoef = 0.0f;
    int64_t now = 0;
    std::array<int, kNumStrings> heldNote { -1, -1, -1, -1, -1 };
    Material agedMaterial = getMaterial (MaterialId::steel); ///< the material with String Age applied
    StringParams ecoString;                                  ///< the Eco string with String Age applied
    void updateMaterial() noexcept;
    std::array<float, kNumStrings> meter {};
    float meterDecay = 0.9998f;
    uint32_t handSlaps = 0;
    EngineParams params;
    Articulation articulation = Articulation::pizz;
    double sampleRate = 48000.0;
    bool sympatheticConfigured = false;
};
} // namespace ssn

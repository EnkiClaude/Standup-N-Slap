// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BodyModel.h"
#include "ssn/Exciters.h"
#include "ssn/HybridString.h"
#include "ssn/Pickups.h"
#include "ssn/Preamp.h"
#include "ssn/StringAllocator.h"
#include "ssn/Sympathetic.h"
#include "ssn/Transients.h"
#include "ssn/Tuning.h"
#include "ssn/WaveguideString.h"

#include <array>

namespace ssn
{
enum class EngineMode { eco = 0, standard = 1 };

/** MIDI layout of the performance layer (docs/PLAN.md §4.2; scientific pitch names). */
namespace midimap
{
    inline constexpr int kKeyswitchFirst = 12; ///< C0 = Pizz, C#0 Thumb, D0 Slap, D#0 Snap, E0 Ghost
    inline constexpr int kKeyswitchLast  = kKeyswitchFirst + (int) Articulation::count - 1;
    inline constexpr int kHandSlapFirst  = 84; ///< C6/C#6 palm, D6/D#6 fingers, E6 heel
    inline constexpr int kHandSlapLast   = 88;

    inline HandPart handPartForNote (int note) noexcept
    {
        return note <= 85 ? HandPart::palm : (note <= 87 ? HandPart::fingers : HandPart::heel);
    }
}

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

    // Body, pickups and preamp (Phase 4)
    float floorDb         = 0.0f;   ///< end-pin / floor coupling, low shelf at 120 Hz
    float sympathetic     = 1.0f;   ///< sympathetic resonance of silent strings, linear (1 = calibrated)
    PickupLevels pickups;           ///< blend; the magnetic level is also scaled by the material
    PreampSettings preamp;

    // Eco (waveguide) engine
    StringParams string;

    float a4Hz       = 440.0f;
    float outputGain = 1.0f; ///< linear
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

    /** velocity 0..1. Keyswitch and hand-slap notes are handled here too (see midimap). */
    void noteOn (int midiNote, float velocity) noexcept;
    void noteOff (int midiNote) noexcept;
    void allNotesOff() noexcept;

    /** Plays a hand slap on all strings (Standard engine). */
    void handSlap (HandPart part, float velocity) noexcept;

    /** Renders numSamples of mono output, overwriting out. If fingerboardPickup is not
        null it receives the fingerboard-pickup stem at unity level, before the preamp
        (Standard engine). */
    void render (float* out, int numSamples, float* fingerboardPickup = nullptr) noexcept;

    Articulation currentArticulation() const noexcept { return articulation; }
    int heldNoteOnString (int stringIndex) const noexcept { return heldNote[(size_t) stringIndex]; }
    bool isStringActive (int stringIndex) const noexcept;
    HybridString& hybridString (int i) noexcept { return hybrid[(size_t) i]; }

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

private:
    StringSetup makeSetup (int stringIndex, int midiNote) const noexcept;
    void raiseMute (size_t s, float sigma) noexcept;

    struct Pulse
    {
        int pos = 0, length = 0, muteAt = -1;
        float peak = 0.0f, position = 0.3f, width = 0.08f, muteSigma = 0.0f;
        bool active = false;
    };

    std::array<WaveguideString, kNumStrings> eco;
    std::array<HybridString, kNumStrings> hybrid;
    std::array<Pulse, kNumStrings> pulses;
    std::array<float, kNumStrings> muteSigma {};
    /** A hand rests on the string (hand slap, all notes off): no sympathetic ringing until the next pluck. */
    std::array<bool, kNumStrings> handMuted {};
    BodyModel body;
    SympatheticStrings sympathetic;
    Pickups pickups;
    Preamp preamp;
    HandSlapNoise clack;
    std::array<int, kNumStrings> heldNote { -1, -1, -1, -1 };
    EngineParams params;
    Articulation articulation = Articulation::pizz;
    double sampleRate = 48000.0;
    bool sympatheticConfigured = false;
};
} // namespace ssn

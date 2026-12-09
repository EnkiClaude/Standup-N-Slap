// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BodyFilter.h"
#include "ssn/HybridString.h"
#include "ssn/StringAllocator.h"
#include "ssn/Tuning.h"
#include "ssn/WaveguideString.h"

#include <array>

namespace ssn
{
enum class EngineMode { eco = 0, standard = 1 };

struct EngineParams
{
    EngineMode mode = EngineMode::standard;

    // Standard (physical) engine
    MaterialId material   = MaterialId::steel;
    float pluckPosition   = 0.40f;  ///< m from the bridge (fit to the user recording)
    float fingerWidth     = 0.04f;  ///< m
    float releaseTime     = 0.003f; ///< s, how gradually the finger lets go (attack softness)
    float pluckAngle      = 0.15f;  ///< 0 = along the top … 1 = pulled straight off the board
    float actionScale     = 0.8f;   ///< × medium action
    float fingerDamping   = 5.0f;   ///< 1/s, stopping-finger loss
    float glideTime       = 0.06f;  ///< s, legato slides on the same string (0 = re-pluck)
    float releaseMuteT60  = 0.15f;  ///< s, decay once the note is released
    float neckLevel       = 1.0f;   ///< fingerboard/neck radiation (click) level, linear

    // Eco (waveguide) engine
    StringParams string;

    float a4Hz       = 440.0f;
    float outputGain = 1.0f; ///< linear
};

/** The instrument: four physical strings, each monophonic, with note→string allocation,
    then the body. Framework-agnostic so it can be unit-tested and used by offline tools. */
class BassEngine
{
public:
    void prepare (double sampleRate);
    void reset() noexcept;
    void setParams (const EngineParams& p) noexcept;

    void noteOn (int midiNote, float velocity) noexcept; ///< velocity 0..1
    void noteOff (int midiNote) noexcept;
    void allNotesOff() noexcept;

    /** Renders numSamples of mono output, overwriting out. */
    void render (float* out, int numSamples) noexcept;

    int heldNoteOnString (int stringIndex) const noexcept { return heldNote[(size_t) stringIndex]; }
    bool isStringActive (int stringIndex) const noexcept;
    HybridString& hybridString (int i) noexcept { return hybrid[(size_t) i]; }

    /** Output scale of the Standard engine (bridge newtons → full scale). */
    static constexpr float kStandardGain = 0.06f;

private:
    StringSetup makeSetup (int stringIndex, int midiNote) const noexcept;

    std::array<WaveguideString, kNumStrings> eco;
    std::array<HybridString, kNumStrings> hybrid;
    BodyFilter body;
    std::array<int, kNumStrings> heldNote { -1, -1, -1, -1 };
    EngineParams params;
    double sampleRate = 48000.0;
};
} // namespace ssn

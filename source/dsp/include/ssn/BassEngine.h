// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/StringAllocator.h"
#include "ssn/Tuning.h"
#include "ssn/WaveguideString.h"

#include <array>

namespace ssn
{
struct EngineParams
{
    StringParams string;
    float a4Hz       = 440.0f;
    float outputGain = 1.0f; ///< linear
};

/** The instrument: four physical strings, each monophonic, with note→string
    allocation. Framework-agnostic so it can be unit-tested and reused by the
    Python/offline renderers. */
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
    bool isStringActive (int stringIndex) const noexcept { return strings[(size_t) stringIndex].isActive(); }

private:
    std::array<WaveguideString, kNumStrings> strings;
    std::array<int, kNumStrings> heldNote { -1, -1, -1, -1 };
    EngineParams params;
};
} // namespace ssn

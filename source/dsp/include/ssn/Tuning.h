// Standup-N-Slap — upright bass physical model
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <array>
#include <cmath>

namespace ssn
{
inline constexpr int kNumStrings = 4;

/** MIDI note numbers of the open strings, lowest first: E1, A1, D2, G2. */
inline constexpr std::array<int, kNumStrings> kOpenStringMidi { 28, 33, 38, 43 };

/** Low-C extension: the E string continues past the nut down to C1 (MIDI 24), stopped by
    the extension's mechanical fingers (EngineParams::lowExtension). */
inline constexpr int kExtensionSemitones = 4;

/** Highest playable semitone above each open string (thumb position, ~2 octaves). */
inline constexpr int kMaxSemitonesAboveOpen = 24;

inline double midiToHz (double midiNote, double a4Hz = 440.0) noexcept
{
    return a4Hz * std::pow (2.0, (midiNote - 69.0) / 12.0);
}
} // namespace ssn

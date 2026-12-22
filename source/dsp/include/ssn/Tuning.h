// Standup-N-Slap — upright bass physical model
// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <array>
#include <cmath>

namespace ssn
{
/** Strings: E A D G, and an optional fifth string, the low B, last (index 4) so the four
    usual strings keep their indices, MIDI channels and CC20 values whether it is fitted or
    not (EngineParams::fiveString). */
inline constexpr int kNumStrings = 5;
inline constexpr int kFourStrings = 4;
inline constexpr int kLowBString = 4;

/** MIDI note numbers of the open strings: E1, A1, D2, G2, then B0. */
inline constexpr std::array<int, kNumStrings> kOpenStringMidi { 28, 33, 38, 43, 23 };

/** The strings from the highest to the lowest open pitch (allocation order). */
inline constexpr std::array<int, kNumStrings> kStringsHighToLow { 3, 2, 1, 0, 4 };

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

// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Tuning.h"

#include <array>
#include <cstdint>

namespace ssn
{
/** How notes are placed on strings (docs/PLAN.md §4.1). With every policy, a note that
    overlaps a held one (after the chord window) stays on that string when it is within
    kLegatoReach semitones: the left hand slides or hammers there instead of crossing. */
enum class AllocationPolicy
{
    lowestPosition = 0, ///< highest string whose open pitch is at or below the note
    preferOpen,         ///< stay in position, but open-string pitches use the open string
    stayInPosition,     ///< keep the left hand where it is (tracks the hand position); stopped notes under the hand beat open strings
    count
};

/** What the allocator knows about each string when a note arrives. */
struct StringState
{
    int heldNote = -1;      ///< note held on the string, -1 if none
    int64_t heldSince = 0;  ///< sample time the held note started
};

/** Decides which physical string plays a MIDI note.

    A held string is "busy" for a short chord window after its note started: a second note
    arriving inside the window is a double stop and goes to another string. After the window
    a note on the same string is a left-hand move (re-stop or legato slide), which is what
    the lowest-position rule gives for walking and slap lines. */
class StringAllocator
{
public:
    /** Phase-0 rule (stateless): returns the string index (0 = E … 3 = G, 4 = low B when
        fitted), or -1 if the note is unplayable. */
    static int stringForNote (int midiNote, bool fiveString = false) noexcept;

    /** True if the note can be stopped on string s (the low B only when fitted). */
    static bool playableOn (int midiNote, int s, bool fiveString = false) noexcept
    {
        if (s < 0 || s >= kNumStrings || (s == kLowBString && ! fiveString))
            return false;
        const int offset = midiNote - kOpenStringMidi[(size_t) s];
        return offset >= 0 && offset <= kMaxSemitonesAboveOpen;
    }

    /** Fits or removes the low B string. */
    void setFiveString (bool on) noexcept { fiveString = on; }
    bool hasFiveStrings() const noexcept { return fiveString; }

    void reset() noexcept { handPosition = kDefaultHandPosition; }

    /** Chooses a string. forcedString ≥ 0 (CC-selected, MPE channel) wins when playable.
        now is the sample time, chordWindow in samples. */
    /** restrike: a note already held on a string is played again there; false (an artificial
        harmonic's stop) treats that string as busy. */
    int allocate (int midiNote, AllocationPolicy policy, int forcedString,
                  const std::array<StringState, kNumStrings>& strings, int64_t now, int64_t chordWindow,
                  bool restrike = true) noexcept;

    /** Left-hand position (semitones above the nut of the first finger), stay-in-position policy. */
    int getHandPosition() const noexcept { return handPosition; }

    static constexpr int kDefaultHandPosition = 1; ///< half position
    static constexpr int kHandSpan = 3;            ///< semitones under the hand without shifting
    static constexpr int kLegatoReach = 5;         ///< semitones a legato note may move along its string

private:
    int handPosition = kDefaultHandPosition;
    bool fiveString = false;
};
} // namespace ssn

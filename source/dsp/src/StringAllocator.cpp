// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/StringAllocator.h"

#include <cstdlib>

namespace ssn
{
int StringAllocator::stringForNote (int midiNote, bool fiveString) noexcept
{
    for (int s : kStringsHighToLow)
        if (playableOn (midiNote, s, fiveString))
            return s;
    return -1;
}

int StringAllocator::allocate (int midiNote, AllocationPolicy policy, int forcedString,
                               const std::array<StringState, kNumStrings>& strings, int64_t now,
                               int64_t chordWindow, bool restrike) noexcept
{
    auto playable = [this] (int note, int s) { return playableOn (note, s, fiveString); };
    auto busy = [&] (int s) {
        const auto& st = strings[(size_t) s];
        if (! restrike && st.heldNote == midiNote)
            return true; // an artificial harmonic's stop: that string is sounding another note
        return st.heldNote >= 0 && st.heldNote != midiNote && now - st.heldSince < chordWindow;
    };

    int chosen = -1;
    if (forcedString >= 0 && playable (midiNote, forcedString))
        chosen = forcedString;
    // A note played again while still held: its own string plays it again.
    for (int s = 0; s < kNumStrings && chosen < 0 && restrike; ++s)
        if (strings[(size_t) s].heldNote == midiNote && playable (midiNote, s))
            chosen = s;

    // Legato: a note that overlaps a held one (after the chord window) stays on its string
    // when the left hand can reach it there: a slide or a hammer-on / pull-off.
    if (chosen < 0)
    {
        int best = kLegatoReach + 1;
        for (int s = 0; s < kNumStrings; ++s) // ties: the earlier index (as with four strings)
        {
            const auto& st = strings[(size_t) s];
            if (st.heldNote < 0 || st.heldNote == midiNote || busy (s) || ! playable (midiNote, s))
                continue;
            const int d = std::abs (midiNote - st.heldNote);
            if (d < best)
            {
                best = d;
                chosen = s;
            }
        }
    }

    if (chosen < 0 && policy == AllocationPolicy::preferOpen)
    {
        for (int s = 0; s < kNumStrings && chosen < 0; ++s)
            if (midiNote == kOpenStringMidi[(size_t) s] && playable (midiNote, s) && ! busy (s))
                chosen = s;
    }

    if (chosen < 0 && (policy == AllocationPolicy::stayInPosition || policy == AllocationPolicy::preferOpen))
    {
        // Cost: how far the hand must shift, plus a large penalty for a string busy with a
        // chord note. In position a stopped note under the hand beats the open string (more
        // control over its length); ties go to the higher string.
        int bestCost = 1 << 20;
        for (int s : kStringsHighToLow)
        {
            if (! playable (midiNote, s))
                continue;
            const int offset = midiNote - kOpenStringMidi[(size_t) s];
            int cost = offset == 0 ? 1 : 0;
            if (offset > 0)
            {
                if (offset < handPosition)
                    cost = handPosition - offset;
                else if (offset > handPosition + kHandSpan)
                    cost = offset - handPosition - kHandSpan;
            }
            if (busy (s))
                cost += 100;
            if (cost < bestCost)
            {
                bestCost = cost;
                chosen = s;
            }
        }
    }

    if (chosen < 0)
    {
        // Lowest position, skipping strings busy with a chord note when another fits.
        for (int s : kStringsHighToLow)
            if (chosen < 0 && playable (midiNote, s) && ! busy (s))
                chosen = s;
        if (chosen < 0)
            chosen = stringForNote (midiNote, fiveString);
    }

    if (chosen >= 0)
    {
        const int offset = midiNote - kOpenStringMidi[(size_t) chosen];
        if (offset > 0)
        {
            if (offset < handPosition)
                handPosition = offset;
            else if (offset > handPosition + kHandSpan)
                handPosition = offset - kHandSpan;
        }
    }
    return chosen;
}
} // namespace ssn

// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/StringAllocator.h"

#include <cstdlib>

namespace ssn
{
int StringAllocator::stringForNote (int midiNote) noexcept
{
    for (int s = kNumStrings - 1; s >= 0; --s)
        if (playableOn (midiNote, s))
            return s;
    return -1;
}

int StringAllocator::allocate (int midiNote, AllocationPolicy policy, int forcedString,
                               const std::array<StringState, kNumStrings>& strings, int64_t now,
                               int64_t chordWindow) noexcept
{
    auto busy = [&] (int s) {
        const auto& st = strings[(size_t) s];
        return st.heldNote >= 0 && st.heldNote != midiNote && now - st.heldSince < chordWindow;
    };

    int chosen = -1;
    if (forcedString >= 0 && playableOn (midiNote, forcedString))
        chosen = forcedString;

    // Legato: a note that overlaps a held one (after the chord window) stays on its string
    // when the left hand can reach it there: a slide or a hammer-on / pull-off.
    if (chosen < 0)
    {
        int best = kLegatoReach + 1;
        for (int s = 0; s < kNumStrings; ++s)
        {
            const auto& st = strings[(size_t) s];
            if (st.heldNote < 0 || st.heldNote == midiNote || busy (s) || ! playableOn (midiNote, s))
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
            if (midiNote == kOpenStringMidi[(size_t) s] && ! busy (s))
                chosen = s;
    }

    if (chosen < 0 && (policy == AllocationPolicy::stayInPosition || policy == AllocationPolicy::preferOpen))
    {
        // Cost: how far the hand must shift, plus a large penalty for a string busy with a
        // chord note. In position a stopped note under the hand beats the open string (more
        // control over its length); ties go to the higher string.
        int bestCost = 1 << 20;
        for (int s = kNumStrings - 1; s >= 0; --s)
        {
            if (! playableOn (midiNote, s))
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
        for (int s = kNumStrings - 1; s >= 0 && chosen < 0; --s)
            if (playableOn (midiNote, s) && ! busy (s))
                chosen = s;
        if (chosen < 0)
            chosen = stringForNote (midiNote);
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

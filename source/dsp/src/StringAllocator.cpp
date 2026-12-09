// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/StringAllocator.h"
#include "ssn/Tuning.h"

namespace ssn
{
int StringAllocator::stringForNote (int midiNote) noexcept
{
    for (int s = kNumStrings - 1; s >= 0; --s)
    {
        const int offset = midiNote - kOpenStringMidi[(size_t) s];
        if (offset >= 0 && offset <= kMaxSemitonesAboveOpen)
            return s;
    }
    return -1;
}
} // namespace ssn

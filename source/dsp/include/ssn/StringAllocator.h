// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

namespace ssn
{
/** Decides which physical string plays a MIDI note.

    Phase-0 policy is "lowest position": the highest string whose open pitch is
    at or below the note, which keeps the left hand near the scroll the way most
    walking and slap lines are played. Other policies (prefer open strings, stay
    in position, MPE channel = string) arrive in Phase 5.
*/
class StringAllocator
{
public:
    /** Returns the string index (0 = E … 3 = G), or -1 if the note is unplayable. */
    static int stringForNote (int midiNote) noexcept;
};
} // namespace ssn

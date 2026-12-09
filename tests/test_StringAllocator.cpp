// SPDX-License-Identifier: AGPL-3.0-only
#include <catch2/catch_test_macros.hpp>

#include "ssn/StringAllocator.h"

using ssn::StringAllocator;

TEST_CASE ("Open strings map to themselves", "[allocator]")
{
    CHECK (StringAllocator::stringForNote (28) == 0); // E1
    CHECK (StringAllocator::stringForNote (33) == 1); // A1
    CHECK (StringAllocator::stringForNote (38) == 2); // D2
    CHECK (StringAllocator::stringForNote (43) == 3); // G2
}

TEST_CASE ("Lowest-position policy picks the highest string at or below the note", "[allocator]")
{
    CHECK (StringAllocator::stringForNote (32) == 0); // G#1 on E string
    CHECK (StringAllocator::stringForNote (40) == 2); // E2 on D string
    CHECK (StringAllocator::stringForNote (60) == 3); // C4 on G string (thumb position)
}

TEST_CASE ("Out-of-range notes are rejected", "[allocator]")
{
    CHECK (StringAllocator::stringForNote (27) == -1);
    CHECK (StringAllocator::stringForNote (43 + 24) == 3);
    CHECK (StringAllocator::stringForNote (43 + 25) == -1);
}

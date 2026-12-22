// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/Presets.h"

#include <array>

namespace ssn::presets
{
namespace
{
    // Choice indices: strings 0 steel / 1 synthetic / 2 gut; body 0 carved / 1 hybrid / 2 plywood;
    // technique 0 pizz / 1 thumb / 2 slap / 3 snap / 4 ghost / 5 arco; groove 0 off / 1 single / 2 double /
    // 3 triplet / 4 swing; groove rate 0 1/2 / 1 1/4 / 2 1/8; piezo 0 foot / 1 wing / 2 adjuster.

    constexpr Setting kRockabilly[] {
        { "strings", 2 }, { "body", 2 }, { "technique", 2 },
        { "action", 1.0f }, { "pullHeight", 1.1f }, { "clickBrightness", 1.3f },
        { "slapGroove", 2 }, { "grooveRate", 1 }, { "grooveVelocity", 0.85f }, { "grooveSwing", 0.55f },
        { "micPosition", 0.2f }, { "micDistance", 0.5f },
        { "eqLow", 1.5f }, { "eqHigh", 2.0f }, { "compression", 0.3f }, { "outputGain", -2.0f },
    };
    constexpr Setting kPsychobilly[] {
        { "strings", 0 }, { "body", 2 }, { "technique", 2 },
        { "action", 1.2f }, { "pullHeight", 1.4f }, { "clickBrightness", 2.0f }, { "clickLevel", 2.0f },
        { "slapGroove", 3 }, { "grooveRate", 1 }, { "grooveVelocity", 1.0f },
        { "micLevel", -6.0f }, { "micPosition", 0.4f }, { "micDistance", 0.25f },
        { "fingerboardLevel", 0.0f },
        { "eqLow", 2.0f }, { "eqMid", -2.0f }, { "eqMidFreq", 500.0f }, { "eqHigh", 3.0f }, { "compression", 0.6f },
        { "outputGain", -2.0f },
    };
    constexpr Setting kSwingSlap[] {
        { "strings", 2 }, { "body", 0 }, { "technique", 2 },
        { "action", 0.8f }, { "pullHeight", 0.85f }, { "clickBrightness", 0.8f },
        { "slapGroove", 4 }, { "grooveRate", 1 }, { "grooveSwing", 0.66f }, { "grooveVelocity", 0.7f },
        { "humanise", 0.4f },
        { "micPosition", -0.2f }, { "micDistance", 0.6f }, { "eqHigh", -1.5f }, { "compression", 0.15f },
    };
    constexpr Setting kWalking[] {
        { "strings", 0 }, { "body", 0 }, { "technique", 0 },
        { "pluckPositionM", 0.45f }, { "pluckAngle", 0.1f }, { "attackSoftness", 0.0015f },
        { "followThrough", 0.7f }, { "humanise", 0.4f }, { "legatoStyle", 2 },
        { "micPosition", 0.1f }, { "micDistance", 0.35f },
        { "piezoLevel", -6.0f }, { "piezoType", 1 },
        { "eqMid", -2.0f }, { "eqMidFreq", 400.0f }, { "compression", 0.2f }, { "outputGain", 4.0f },
    };
    constexpr Setting kGrowl[] {
        { "strings", 0 }, { "body", 0 }, { "technique", 0 },
        { "pluckPositionM", 0.52f }, { "fingerWidthM", 0.06f }, { "pluckAngle", 0.35f },
        { "action", 1.3f }, { "clickLevel", 3.0f },
        { "micPosition", 0.3f }, { "micDistance", 0.3f },
        { "eqMid", 2.0f }, { "eqMidFreq", 800.0f }, { "compression", 0.25f }, { "outputGain", 4.0f },
    };
    constexpr Setting kBluegrass[] {
        { "strings", 1 }, { "body", 1 }, { "technique", 0 },
        { "pluckPositionM", 0.5f }, { "fingerWidthM", 0.06f }, { "attackSoftness", 0.002f },
        { "releaseDecay", 0.08f }, { "stoppedDamping", 9.0f }, { "followThrough", 0.8f },
        { "micPosition", -0.3f }, { "micDistance", 0.25f }, { "floorCoupling", 3.0f },
        { "eqLow", 1.0f }, { "compression", 0.2f }, { "outputGain", 4.0f },
    };
    constexpr Setting kStudio[] {
        { "strings", 0 }, { "body", 0 }, { "technique", 0 },
        { "micDistance", 0.35f },
        { "piezoLevel", -3.0f }, { "piezoType", 0 },
        { "eqLow", -1.0f }, { "compression", 0.35f }, { "outputGain", 2.0f },
    };
    constexpr Setting kBallad[] {
        { "strings", 2 }, { "body", 0 }, { "technique", 0 },
        { "pluckPositionM", 0.48f }, { "fingerWidthM", 0.07f }, { "attackSoftness", 0.003f },
        { "releaseDecay", 0.4f }, { "vibratoDepth", 25.0f }, { "vibratoDelay", 0.4f }, { "vibratoRate", 4.8f },
        { "legatoStyle", 0 }, { "glideTime", 0.1f },
        { "micPosition", -0.4f }, { "micDistance", 0.5f },
        { "eqHigh", -3.0f }, { "compression", 0.1f }, { "outputGain", 10.0f },
    };

    constexpr Setting kArco[] {
        { "strings", 0 }, { "body", 0 }, { "technique", 5 },
        { "bowPositionM", 0.12f }, { "bowPressure", 0.7f }, { "bowAttack", 0.15f },
        { "releaseDecay", 0.3f }, { "legatoStyle", 2 },
        { "vibratoDepth", 15.0f }, { "vibratoDelay", 0.35f }, { "vibratoRate", 5.2f },
        { "micPosition", 0.0f }, { "micDistance", 0.8f },
        { "eqHigh", -3.0f }, { "compression", 0.1f }, { "outputGain", 8.0f },
    };

    constexpr Setting kLowC[] {
        { "strings", 1 }, { "body", 0 }, { "technique", 5 }, { "lowExtension", 1 },
        { "bowPositionM", 0.16f }, { "bowPressure", 0.8f }, { "bowAttack", 0.2f },
        { "releaseDecay", 0.5f }, { "legatoStyle", 0 }, { "glideTime", 0.08f },
        { "vibratoDepth", 12.0f }, { "vibratoDelay", 0.4f }, { "vibratoRate", 5.0f },
        { "micPosition", 0.3f }, { "micDistance", 1.5f },
        { "eqLow", 1.0f }, { "eqHigh", -4.0f }, { "compression", 0.15f }, { "outputGain", 6.5f },
    };

    constexpr Setting kThrownBow[] {
        { "strings", 0 }, { "body", 0 }, { "technique", 6 }, { "ricochet", 4 },
        { "bowPositionM", 0.11f }, { "bowPressure", 0.7f }, { "releaseDecay", 0.6f },
        { "micPosition", 0.4f }, { "micDistance", 1.0f },
        { "eqLow", 0.0f }, { "eqHigh", -2.0f }, { "compression", 0.2f }, { "outputGain", 6.0f },
    };

    constexpr Setting kDeadGut[] {
        { "strings", 2 }, { "stringAge", 0.85f }, { "body", 2 }, { "technique", 2 },
        { "action", 1.2f }, { "pullHeight", 1.0f }, { "clickBrightness", 1.1f },
        { "slapGroove", 1 }, { "grooveRate", 1 }, { "grooveVelocity", 0.8f },
        { "micPosition", 0.3f }, { "micDistance", 0.6f },
        { "eqLow", 2.0f }, { "eqHigh", 1.0f }, { "compression", 0.35f }, { "outputGain", -1.0f },
    };
    constexpr Setting kFiveJazz[] {
        { "strings", 0 }, { "body", 0 }, { "technique", 0 }, { "fiveString", 1 },
        { "stringAge", 0.3f }, { "pluckPositionM", 0.42f }, { "pluckAngle", 0.1f },
        { "followThrough", 0.6f }, { "humanise", 0.35f }, { "legatoStyle", 2 },
        { "micPosition", 0.15f }, { "micDistance", 0.4f },
        { "piezoLevel", -8.0f }, { "piezoType", 1 },
        { "eqMid", -1.5f }, { "eqMidFreq", 350.0f }, { "compression", 0.25f }, { "outputGain", 9.0f },
    };

    constexpr std::array<Preset, 13> kFactory { {
        { "Memphis Slap '54", "Gut strings on a plywood bass, double slap groove: 1950s rockabilly.", Phrase::slap, kRockabilly },
        { "Psychobilly Steel", "Steel strings, high action, triplet slaps, slap pickup blended with a close mic.", Phrase::slap, kPsychobilly },
        { "Swing Slap Gut", "Carved bass with gut strings, swung grace slaps: 1930s swing.", Phrase::slap, kSwingSlap },
        { "Uptown Walking", "Modern jazz walking: steel strings, carved bass, mic plus bridge-wing piezo.", Phrase::walking, kWalking },
        { "Growl Pizz", "High action, pulled off the board near the end of the fingerboard: a growling pizz.", Phrase::walking, kGrowl },
        { "Bluegrass Thump", "Synthetic strings, short notes, plucked over the fingerboard, mic toward the f-hole.", Phrase::walking, kBluegrass },
        { "Studio Piezo + Mic", "Neutral studio sound: mic in front of the bridge plus a bridge-foot piezo.", Phrase::walking, kStudio },
        { "Dark Ballad", "Gut strings, soft wide finger, slow vibrato, mic toward the f-hole.", Phrase::ballad, kBallad },
        { "Arco Section", "Bowed: steel strings on a carved bass, mic at a distance. CC11 shapes the bow.", Phrase::arco, kArco },
        { "Orchestral Low C", "Bowed synthetic strings with a low-C extension, bow towards the fingerboard, mic further back.", Phrase::lowArco, kLowC },
        { "Dead Gut Slap", "Old gut strings on a plywood bass: a dull, woody thump with single slaps.", Phrase::slap, kDeadGut },
        { "Five-String Walking", "Steel five-string on a carved bass: walking lines that go down to the low B.", Phrase::lowWalking, kFiveJazz },
        { "Thrown Bow", "Ricochet: each spiccato stroke is thrown and bounces four times. Steel strings, carved bass.", Phrase::arco, kThrownBow },
    } };
} // namespace

std::span<const Preset> factory() noexcept { return kFactory; }

params::Values values (const Preset& p) noexcept
{
    auto v = params::defaults();
    for (const auto& s : p.settings)
    {
        const int i = params::indexOf (s.id);
        if (i >= 0)
            v[(size_t) i] = params::sanitise (i, s.value);
    }
    return v;
}
} // namespace ssn::presets

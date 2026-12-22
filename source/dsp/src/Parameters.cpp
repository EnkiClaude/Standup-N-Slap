// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/Parameters.h"

#include <algorithm>
#include <cmath>

namespace ssn::params
{
namespace
{
    constexpr Info real (std::string_view id, int version, std::string_view name, float min, float max, float def,
                         Unit unit, float skew = 1.0f, float step = 0.0f)
    {
        Info i { id, version, name, Kind::real, min, max, def };
        i.unit = unit;
        i.skew = skew;
        i.step = step;
        return i;
    }

    constexpr Info choice (std::string_view id, int version, std::string_view name, int def,
                           std::array<std::string_view, 10> names, int n)
    {
        Info i { id, version, name, Kind::choice, 0.0f, (float) (n - 1), (float) def };
        i.step = 1.0f;
        i.choices = names;
        i.numChoices = n;
        return i;
    }

    constexpr Info toggle (std::string_view id, int version, std::string_view name, bool def)
    {
        Info i { id, version, name, Kind::toggle, 0.0f, 1.0f, def ? 1.0f : 0.0f };
        i.step = 1.0f;
        return i;
    }

    // Order = Index order (checked by the tests) = host parameter order.
    constexpr std::array<Info, count> kTable { {
        choice ("engine", 2, "Engine", 1, { "Eco", "Standard" }, 2),
        choice ("strings", 2, "Strings", 0, { "Steel", "Synthetic", "Gut" }, 3),
        real ("pluckPositionM", 2, "Pluck Position", 0.15f, 0.60f, 0.40f, Unit::centimetres),
        real ("fingerWidthM", 2, "Finger Width", 0.005f, 0.12f, 0.04f, Unit::centimetres),
        real ("attackSoftness", 2, "Attack Softness", 0.0005f, 0.012f, 0.0012f, Unit::milliseconds, 0.5f),
        real ("pluckAngle", 2, "Pull Off Board", 0.0f, 1.0f, 0.15f, Unit::percent),
        choice ("technique", 3, "Technique", 0, { "Pizz", "Thumb", "Slap", "Snap", "Ghost", "Arco", "Spiccato", "Tremolo", "Col legno" }, 9),
        real ("action", 2, "Action", 0.0f, 1.5f, 0.8f, Unit::percent),
        real ("pullHeight", 3, "Slap Pull Height", 0.4f, 1.6f, 1.0f, Unit::percent),
        real ("clickBrightness", 3, "Click Brightness", 0.25f, 4.0f, 1.0f, Unit::percent, 0.5f),
        real ("handSlapLevel", 3, "Hand-Slap Level", -40.0f, 12.0f, 0.0f, Unit::noiseDb, 1.0f, 0.1f),
        real ("handSlapMute", 3, "Hand-Slap Mute", 0.0f, 1.0f, 1.0f, Unit::percent),
        real ("ghostThreshold", 3, "Ghost Velocity", 0.0f, 0.5f, 0.1f, Unit::percent),
        real ("stoppedDamping", 2, "Stopped-Note Damping", 0.0f, 20.0f, 5.0f, Unit::perSecond, 0.6f),
        real ("glideTime", 2, "Legato Slide", 0.0f, 0.3f, 0.06f, Unit::milliseconds, 0.6f),
        real ("releaseDecay", 2, "Release Decay", 0.03f, 2.0f, 0.15f, Unit::seconds, 0.4f),
        real ("clickLevel", 2, "Click Level", -40.0f, 12.0f, 0.0f, Unit::noiseDb, 1.0f, 0.1f),
        real ("floorCoupling", 4, "Floor Coupling", -6.0f, 9.0f, 0.0f, Unit::db, 1.0f, 0.1f),
        choice ("body", 6, "Body", 0, { "Carved", "Hybrid", "Plywood" }, 3),
        real ("sympathetic", 4, "Sympathetic Strings", 0.0f, 4.0f, 1.0f, Unit::percent, 0.5f),
        real ("micLevel", 4, "Mic Level", -60.0f, 12.0f, 0.0f, Unit::pickupDb, 1.0f, 0.1f),
        real ("micPosition", 6, "Mic Position", -1.0f, 1.0f, 0.0f, Unit::bipolar),
        real ("micDistance", 6, "Mic Distance", MicModel::kMinDistance, MicModel::kMaxDistance,
              MicModel::kReferenceDistance, Unit::metres, 0.5f),
        real ("piezoLevel", 4, "Piezo Level", -60.0f, 12.0f, -60.0f, Unit::pickupDb, 1.0f, 0.1f),
        choice ("piezoType", 4, "Piezo Type", 0, { "Bridge Foot", "Bridge Wing", "Adjuster" }, 3),
        real ("magneticLevel", 4, "Magnetic Level", -60.0f, 12.0f, -60.0f, Unit::pickupDb, 1.0f, 0.1f),
        real ("fingerboardLevel", 4, "Fingerboard Pickup Level", -60.0f, 12.0f, -60.0f, Unit::pickupDb, 1.0f, 0.1f),
        real ("eqLow", 4, "EQ Low", -12.0f, 12.0f, 0.0f, Unit::db, 1.0f, 0.1f),
        real ("eqMid", 4, "EQ Mid", -12.0f, 12.0f, 0.0f, Unit::db, 1.0f, 0.1f),
        real ("eqMidFreq", 4, "EQ Mid Frequency", 100.0f, 3000.0f, 700.0f, Unit::hertz, 0.3f),
        real ("eqHigh", 4, "EQ High", -12.0f, 12.0f, 0.0f, Unit::db, 1.0f, 0.1f),
        real ("compression", 4, "Compression", 0.0f, 1.0f, 0.0f, Unit::percent),
        choice ("stringAllocation", 5, "String Allocation", 0, { "Lowest Position", "Prefer Open", "Stay in Position" }, 3),
        toggle ("stringByChannel", 5, "String by MIDI Channel", false),
        choice ("legatoStyle", 5, "Legato Style", 2, { "Slide", "Hammer / Pull", "Auto" }, 3),
        real ("vibratoRate", 5, "Vibrato Rate", 3.5f, 7.0f, 5.0f, Unit::hertz),
        real ("vibratoDepth", 5, "Vibrato Depth", 0.0f, 50.0f, 20.0f, Unit::cents),
        real ("vibratoDelay", 5, "Vibrato Delay", 0.0f, 1.0f, 0.25f, Unit::milliseconds),
        real ("scoopAmount", 5, "Scoop Amount", 0.5f, 5.0f, 2.0f, Unit::semitones),
        real ("scoopTime", 5, "Scoop Time", 0.03f, 0.3f, 0.1f, Unit::milliseconds),
        real ("fallAmount", 5, "Fall-Off Amount", 1.0f, 12.0f, 5.0f, Unit::semitones),
        real ("fallTime", 5, "Fall-Off Time", 0.1f, 1.0f, 0.3f, Unit::milliseconds),
        real ("slideNoise", 5, "Slide Noise", -40.0f, 12.0f, 0.0f, Unit::noiseDb, 1.0f, 0.1f),
        real ("hammerNoise", 5, "Hammer Noise", -40.0f, 12.0f, 0.0f, Unit::noiseDb, 1.0f, 0.1f),
        real ("releaseNoise", 5, "Release Noise", -40.0f, 12.0f, 0.0f, Unit::noiseDb, 1.0f, 0.1f),
        real ("followThrough", 5, "Follow-Through", 0.0f, 1.0f, 0.5f, Unit::percent),
        real ("bowPositionM", 7, "Bow Position", 0.03f, 0.30f, 0.12f, Unit::centimetres),
        real ("bowPressure", 7, "Bow Pressure", 0.1f, 1.5f, 0.7f, Unit::percent, 0.6f),
        real ("bowAttack", 7, "Bow Attack", 0.02f, 0.5f, 0.15f, Unit::milliseconds, 0.5f),
        real ("rosinNoise", 7, "Rosin Noise", 0.0f, 1.0f, 0.25f, Unit::percent),
        real ("tremoloRate", 8, "Tremolo Rate", 4.0f, 20.0f, 10.0f, Unit::perSecond),
        real ("ricochet", 9, "Ricochet", 0.0f, 6.0f, 0.0f, Unit::none, 1.0f, 1.0f),
        toggle ("harmonics", 8, "Harmonics", false),
        toggle ("lowExtension", 8, "Low C Extension", false),
        toggle ("fiveString", 9, "Five Strings", false),
        real ("stringAge", 9, "String Age", 0.0f, 1.0f, 0.0f, Unit::percent),
        choice ("slapGroove", 5, "Slap Groove", 0, { "Off", "Single", "Double", "Triplet", "Swing" }, 5),
        choice ("grooveRate", 5, "Groove Rate", 1, { "1/2", "1/4", "1/8" }, 3),
        real ("grooveSwing", 5, "Groove Swing", 0.5f, 0.75f, 0.5f, Unit::percent),
        real ("grooveVelocity", 5, "Groove Slap Velocity", 0.0f, 1.5f, 0.8f, Unit::percent),
        real ("grooveTiming", 5, "Groove Timing Spread", 0.0f, 0.015f, 0.004f, Unit::milliseconds),
        toggle ("grooveAccent", 5, "Groove Accent 2 & 4", true),
        toggle ("grooveAlternate", 5, "Groove Palm/Fingers", true),
        real ("humanise", 5, "Humanise", 0.0f, 1.0f, 0.3f, Unit::percent),
        real ("bendRange", 5, "Pitch-Bend Range", 0.0f, 12.0f, 2.0f, Unit::semitones, 1.0f, 1.0f),
        toggle ("mpe", 5, "MPE", false),
        real ("mpeBendRange", 5, "MPE Bend Range", 1.0f, 96.0f, 48.0f, Unit::semitones, 1.0f, 1.0f),
        real ("sustain", 1, "Eco Sustain (T60)", 0.3f, 10.0f, 3.0f, Unit::seconds, 0.5f),
        real ("brightness", 1, "Eco Brightness", 0.0f, 1.0f, 0.6f, Unit::percent),
        real ("tuningA4", 1, "Tuning (A4)", 415.0f, 466.0f, 440.0f, Unit::hertz, 1.0f, 0.1f),
        real ("outputGain", 1, "Output", -48.0f, 12.0f, 0.0f, Unit::db, 1.0f, 0.1f),
    } };

    float dbToGain (float db) noexcept { return std::pow (10.0f, db / 20.0f); }
    float level (float db, float offDb) noexcept { return db <= offDb ? 0.0f : dbToGain (db); }
    int index (float v, int n) noexcept { return std::clamp ((int) std::lround (v), 0, n - 1); }
} // namespace

const std::array<Info, count>& table() noexcept { return kTable; }

int indexOf (std::string_view id) noexcept
{
    for (int i = 0; i < count; ++i)
        if (kTable[(size_t) i].id == id)
            return i;
    return -1;
}

Values defaults() noexcept
{
    Values v {};
    for (int i = 0; i < count; ++i)
        v[(size_t) i] = kTable[(size_t) i].def;
    return v;
}

float sanitise (int i, float value) noexcept
{
    const auto& p = kTable[(size_t) i];
    if (! std::isfinite (value))
        return p.def;
    float v = std::clamp (value, p.min, p.max);
    if (p.step > 0.0f)
    {
        // A value already on the grid is kept as it is: recomputing min + step·k is not exact
        // in float (0.1 is not representable, and FMA contraction differs between compilers).
        const double k = std::round (((double) v - p.min) / p.step);
        const double snapped = (double) p.min + (double) p.step * k;
        if (std::abs (snapped - (double) v) > 1.0e-4 * p.step)
            v = std::clamp ((float) snapped, p.min, p.max);
    }
    return v;
}

float toNormalised (int i, float value) noexcept
{
    const auto& p = kTable[(size_t) i];
    const float x = (sanitise (i, value) - p.min) / (p.max - p.min);
    return p.skew == 1.0f ? x : std::pow (x, p.skew);
}

float fromNormalised (int i, float normalised) noexcept
{
    const auto& p = kTable[(size_t) i];
    float x = std::clamp (normalised, 0.0f, 1.0f);
    if (p.skew != 1.0f && x > 0.0f)
        x = std::exp (std::log (x) / p.skew);
    return sanitise (i, p.min + (p.max - p.min) * x);
}

void apply (const Values& v, EngineParams& p, PerformerParams& pp) noexcept
{
    auto at = [&v] (Index i) { return sanitise (i, v[(size_t) i]); };

    p.mode           = at (engine) > 0.5f ? EngineMode::standard : EngineMode::eco;
    p.material       = (MaterialId) index (at (strings), 3);
    p.articulation   = (Articulation) index (at (technique), (int) Articulation::count);
    p.exciter.pluckPosition = at (pluckPosition);
    p.exciter.fingerWidth   = at (fingerWidth);
    p.exciter.releaseTime   = at (attackSoftness);
    p.exciter.pluckAngle    = at (pluckAngle);
    p.exciter.pullHeight    = at (pullHeight);
    p.actionScale    = at (action);
    p.clickBrightness = at (clickBrightness);
    p.handSlapLevel  = level (at (handSlapLevel), kNoiseOffDb);
    p.handSlapMute   = at (handSlapMute);
    p.ghostThreshold = at (ghostThreshold);
    p.fingerDamping  = at (stoppedDamping);
    p.glideTime      = at (glideTime);
    p.releaseMuteT60 = at (releaseDecay);
    p.neckLevel      = level (at (clickLevel), kNoiseOffDb);

    p.floorDb          = at (floorCoupling);
    p.bodyConstruction = 0.5f * (float) index (at (body), 3);
    p.sympathetic      = at (sympathetic);
    p.mic.position     = at (micPosition);
    p.mic.distance     = at (micDistance);
    p.pickups.mic      = level (at (micLevel), kPickupOffDb);
    p.pickups.piezo    = level (at (piezoLevel), kPickupOffDb);
    p.pickups.piezoType = (PiezoType) index (at (piezoType), (int) PiezoType::count);
    p.pickups.magnetic    = level (at (magneticLevel), kPickupOffDb);
    p.pickups.fingerboard = level (at (fingerboardLevel), kPickupOffDb);
    p.preamp.lowDb   = at (eqLow);
    p.preamp.midDb   = at (eqMid);
    p.preamp.midHz   = at (eqMidFreq);
    p.preamp.highDb  = at (eqHigh);
    p.preamp.compression = at (compression);

    p.string.t60Seconds    = at (ecoSustain);
    p.string.brightness    = at (ecoBrightness);
    p.string.pluckPosition = std::clamp (p.exciter.pluckPosition / kScaleLength, 0.1f, 0.5f);
    p.string.fingerWidth   = std::clamp (p.exciter.fingerWidth / kScaleLength, 0.0f, 0.15f);
    p.a4Hz       = at (tuningA4);
    p.outputGain = 1.0f;

    p.allocation     = (AllocationPolicy) index (at (stringAllocation), (int) AllocationPolicy::count);
    p.legatoStyle    = (LegatoStyle) index (at (legatoStyle), (int) LegatoStyle::count);
    p.vibratoRate    = at (vibratoRate);
    p.vibratoDepth   = at (vibratoDepth);
    p.vibratoDelay   = at (vibratoDelay);
    p.scoopSemitones = at (scoopAmount);
    p.scoopTime      = at (scoopTime);
    p.fallSemitones  = at (fallAmount);
    p.fallTime       = at (fallTime);
    p.slideNoise     = level (at (slideNoise), kNoiseOffDb);
    p.hammerNoise    = level (at (hammerNoise), kNoiseOffDb);
    p.releaseNoise   = level (at (releaseNoise), kNoiseOffDb);
    p.followThrough  = at (followThrough);
    p.bowPosition    = at (bowPosition);
    p.bowPressure    = at (bowPressure);
    p.bowAttack      = at (bowAttack);
    p.rosinNoise     = 0.3f * at (rosinNoise);
    p.tremoloRate    = at (tremoloRate);
    p.ricochetBounces = (int) std::lround (at (ricochet));
    p.harmonics      = at (harmonics) > 0.5f;
    p.lowExtension   = at (lowExtension) > 0.5f;
    p.fiveString     = at (fiveString) > 0.5f;
    p.stringAge      = at (stringAge);

    pp.groove        = (GrooveMode) index (at (slapGroove), (int) GrooveMode::count);
    static constexpr float kRates[] = { 2.0f, 1.0f, 0.5f };
    pp.grooveRate    = kRates[index (at (grooveRate), 3)];
    pp.grooveSwing   = at (grooveSwing);
    pp.grooveVelocity = at (grooveVelocity);
    pp.grooveTiming  = at (grooveTiming);
    pp.grooveAccent  = at (grooveAccent) > 0.5f;
    pp.grooveAlternate = at (grooveAlternate) > 0.5f;
    pp.humanise      = at (humanise);
    pp.bendRange     = at (bendRange);
    pp.mpe           = at (mpe) > 0.5f;
    pp.mpeBendRange  = at (mpeBendRange);
    pp.stringSelect  = at (stringByChannel) > 0.5f ? StringSelect::channel : StringSelect::allocator;
}

float outputGainLinear (const Values& v) noexcept
{
    return dbToGain (sanitise (outputGain, v[(size_t) outputGain]));
}
} // namespace ssn::params

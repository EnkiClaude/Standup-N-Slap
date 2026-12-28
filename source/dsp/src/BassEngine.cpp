// SPDX-License-Identifier: AGPL-3.0-only
#include "ssn/BassEngine.h"
#include "ssn/Denormals.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ssn
{
void BassEngine::prepare (double fs)
{
    sampleRate = fs;
    updateMaterial();
    for (size_t s = 0; s < eco.size(); ++s)
    {
        // Allow a few semitones of headroom below the open string (scordatura / extension).
        const auto lowest = (float) midiToHz (kOpenStringMidi[s] - 5, 440.0);
        eco[s].prepare (fs, lowest * 0.95f);
        ecoBowed[s].prepare (fs, lowest * 0.95f);
    }
    for (int s = 0; s < kNumStrings; ++s)
    {
        hybrid[(size_t) s].setStop (makeSetup (s, kOpenStringMidi[(size_t) s]), 0.0f);
        hybrid[(size_t) s].prepare (fs);
    }
    meterDecay = (float) std::pow (0.1, 1.0 / (0.25 * fs)); // −20 dB in 0.25 s
    body.setConstruction (params.bodyConstruction);
    body.prepare (fs);
    mic.setSettings (params.mic);
    mic.prepare (fs);
    sympathetic.prepare (fs);
    pickups.prepare (fs);
    preamp.prepare (fs);
    clack.prepare (fs);
    bursts.prepare (fs);
    for (auto& q : squeaks)
        q.prepare (fs);
    bendCoef = 1.0f - (float) std::exp (-1.0 / (0.005 * fs));
    vibCoef = 1.0f - (float) std::exp (-1.0 / (0.03 * fs));
    speedCoef = 1.0f - (float) std::exp (-1.0 / (0.004 * fs));
    bowForceCoef = 1.0f - (float) std::exp (-1.0 / (0.008 * fs)); // the bow settles on the string
    bowLiftCoef = 1.0f - (float) std::exp (-1.0 / (0.03 * fs));   // and lifts off it
    bowBounceCoef = 1.0f - (float) std::exp (-1.0 / (0.0015 * fs)); // a ricochet bounce leaves at once
    easeCoef = 1.0f - (float) std::exp (-1.0 / (kEaseTime * fs));
    reset();
    sympatheticConfigured = false; // its modes depend on the sample rate
    setParams (params);
}

void BassEngine::reset() noexcept
{
    for (auto& s : eco)
        s.reset();
    for (auto& s : ecoBowed)
        s.reset();
    ecoSemis.fill (0.0f);
    for (auto& s : hybrid)
    {
        s.reset();
        s.setExternalForce (0.3f, 0.08f, 0.0f);
        s.setMute (0.0f);
    }
    for (auto& p : pulses)
        p = {};
    knock = {};
    for (auto& b : bows)
        b = {};
    touchHold.fill (0);
    harmonicHeld.fill (false);
    strokeStartedAt = -1;
    strokeStrings = 0;
    gateStop = 0;
    sympatheticConfigured = false; // the E string's bank was tuned to the machine's old stop
    for (auto& s : hybrid)
        s.setTouch (0.5f, kTouchWidth, 0.0f);
    bowDir = -1.0f;
    bowExpr = bowExprTarget;
    muteSigma.fill (0.0f);
    handMuted.fill (false);
    meter.fill (0.0f);
    body.reset();
    mic.reset();
    sympathetic.reset();
    pickups.reset();
    preamp.reset();
    clack.reset();
    bursts.reset();
    for (auto& q : squeaks)
        q.reset();
    for (auto& e : expr)
        e = {};
    for (auto& s : hybrid)
        s.setPitchOffset (0.0f);
    heldSince.fill (0);
    allocator.reset();
    globalBendTarget = globalBend = globalVibratoTarget = globalVibrato = 0.0f;
    now = 0;
    heldNote.fill (-1);
}

void BassEngine::setParams (const EngineParams& p) noexcept
{
    const bool modeChanged = p.mode != params.mode;
    const bool extensionChanged = p.lowExtension != params.lowExtension || p.fiveString != params.fiveString;
    const bool stringChanged = p.material != params.material || p.actionScale != params.actionScale
                               || p.fingerDamping != params.fingerDamping || p.a4Hz != params.a4Hz
                               || p.clickBrightness != params.clickBrightness || p.stringAge != params.stringAge;
    if (p.articulation != params.articulation)
        articulation = p.articulation; // the latest of parameter change / keyswitch wins
    params = p;
    updateMaterial();
    for (auto& s : eco)
        s.setParams (ecoString);
    body.setNeckLevel (params.neckLevel);
    body.setFloorDb (params.floorDb);
    body.setConstruction (params.bodyConstruction);
    mic.setSettings (params.mic);
    sympathetic.setLevel (params.sympathetic);
    sympathetic.setPresent (kLowBString, params.fiveString);
    allocator.setFiveString (params.fiveString);
    auto levels = params.pickups;
    levels.magnetic *= kMagneticSensitivity[(size_t) params.material];
    pickups.setLevels (levels);
    // Levels glide while something sounds (no zipper noise); on a silent bass they apply at once.
    bool sounding = false;
    for (size_t s = 0; s < hybrid.size(); ++s)
        sounding = sounding || hybrid[s].isActive() || eco[s].isActive() || ecoBowed[s].isActive();
    if (! sounding)
    {
        pickups.snapLevels();
        body.snapLevels();
    }
    preamp.setSettings (params.preamp);
    if (stringChanged || modeChanged || ! sympatheticConfigured || extensionChanged)
    {
        for (int s = 0; s < kNumStrings; ++s)
            sympathetic.configure (s, agedMaterial, params.a4Hz, s == 0 ? extensionStop() : 0);
        sympatheticConfigured = true;
    }

    if (modeChanged)
        reset();
    else if (stringChanged)
    {
        // Re-stop each string at its current note with the new material / setup.
        for (int s = 0; s < kNumStrings; ++s)
        {
            auto setup = makeSetup (s, kOpenStringMidi[(size_t) s]);
            setup.contactStiffnessScale *= noteStiffness[(size_t) s];
            hybrid[(size_t) s].restring (setup); // a slide in progress carries on to its note
            // A bow already drawing follows the new tension / tuning, and so does a held
            // Eco bowed note.
            auto& b = bows[(size_t) s];
            if (b.held || b.force > 0.0f)
                b.impedance = stringImpedance ((size_t) s);
            if (params.mode == EngineMode::eco && heldNote[(size_t) s] >= 0 && ecoBowed[(size_t) s].isActive())
            {
                const float lengthRatio = std::exp2 (-ecoSemis[(size_t) s] / 12.0f);
                const float contact = std::max (0.015f, params.bowPosition * std::pow (lengthRatio, kBowFollow));
                ecoBowed[(size_t) s].setNote ((float) midiToHz (heldNote[(size_t) s], params.a4Hz), stringImpedance ((size_t) s),
                                              ecoString.t60Seconds, ecoString.brightness, contact / (kScaleLength * lengthRatio));
            }
        }
    }
}

void BassEngine::updateMaterial() noexcept
{
    // String age [est]: old strings lose their highs first (corroded windings, a stiffer
    // and lossier core), sustain less, and their uneven mass splits the polarisations.
    const float age = std::clamp (params.stringAge, 0.0f, 1.0f);
    agedMaterial = getMaterial (params.material);
    agedMaterial.t60Fc *= 1.0f - kAgeHighLoss * age;
    agedMaterial.t60Dc *= 1.0f - kAgeSustainLoss * age;
    agedMaterial.polDetuneCents += kAgeBeatCents * age;
    ecoString = params.string;
    ecoString.t60Seconds *= 1.0f - kAgeSustainLoss * age;
    ecoString.brightness *= 1.0f - kAgeHighLoss * age;
}

StringSetup BassEngine::makeSetup (int stringIndex, int midiNote) const noexcept
{
    StringSetup s;
    s.stringIndex = stringIndex;
    s.semitones = (float) (midiNote - kOpenStringMidi[(size_t) stringIndex]);
    s.material = &agedMaterial;
    s.actionScale = params.actionScale;
    s.a4Hz = params.a4Hz;
    s.fingerDamping = params.fingerDamping;
    s.contactStiffnessScale = params.clickBrightness;
    return s;
}

float BassEngine::stringSemitones (int s) const noexcept
{
    if (params.mode == EngineMode::standard)
        return hybrid[(size_t) s].soundingSemitones();
    const int n = heldNote[(size_t) s];
    return n < 0 ? 0.0f : (float) (n - kOpenStringMidi[(size_t) s]);
}

bool BassEngine::isStringActive (int s) const noexcept
{
    return params.mode == EngineMode::eco ? eco[(size_t) s].isActive() || ecoBowed[(size_t) s].isActive()
                                          : hybrid[(size_t) s].isActive();
}

void BassEngine::raiseMute (size_t s, float sigma) noexcept
{
    // Mutes only ever get firmer until the next pluck lifts them.
    if (sigma > muteSigma[s])
    {
        muteSigma[s] = sigma;
        hybrid[s].setMute (sigma);
    }
}

namespace
{
    /** Distance of the stopping finger from the nut, m. */
    float stopFromNut (float semitones) noexcept
    {
        return kScaleLength * (1.0f - std::exp2 (-semitones / 12.0f));
    }

    // Winding pitch (m) and squeak level of each string material (steel, synthetic, gut) [est].
    constexpr float kWindingPitch[3] = { 0.0008f, 0.0010f, 0.0015f };
    constexpr float kSqueakLevel[3] = { 1.0f, 0.6f, 0.15f };

    const NoiseBursts::Spec kHammerTap { 2500.0f, 1.0f, 0.004f, 180.0f, 0.6f, 0.008f };
    const NoiseBursts::Spec kPullFlick { 1400.0f, 1.2f, 0.003f, 0.0f, 0.0f, 0.01f };
    const NoiseBursts::Spec kFingerLift { 1800.0f, 0.8f, 0.005f, 120.0f, 0.3f, 0.01f };
    const NoiseBursts::Spec kRestThump { 350.0f, 0.7f, 0.008f, 110.0f, 1.5f, 0.012f };
    // Levels at noise parameter 1, set against the note (docs/design/performance.md §3):
    // tap ≈ −22 dB, finger lift ≈ −30 dB, rest-stroke thump ≈ −28 dB re note peak.
    constexpr float kTapLevel = 0.6f, kReleaseLevel = 0.12f, kRestLevel = 0.4f;
    constexpr float kHammerAmplitude = 0.0025f; ///< m at velocity 1 [est]
    constexpr float kPullAmplitude = 0.002f;    ///< m at velocity 1 [est]
    constexpr float kRestDelay = 0.012f; ///< s from pluck to the finger landing on the next string
    // Col legno: the wood of the stick on the string, a short bright knock [est].
    const NoiseBursts::Spec kStickClick { 3200.0f, 1.3f, 0.0025f, 700.0f, 0.4f, 0.004f };
    constexpr float kStickLevel = 0.5f;
    // The extension machine's fingers (metal on the string, the lever) [est].
    const NoiseBursts::Spec kGateClack { 1100.0f, 1.1f, 0.006f, 140.0f, 0.8f, 0.012f };
    constexpr float kGateLevel = 0.5f;
}

int BassEngine::stringOfNote (int midiNote) const noexcept
{
    for (int s = 0; s < kNumStrings; ++s)
        if (heldNote[(size_t) s] == midiNote)
            return s;
    return -1;
}

void BassEngine::setStringBend (int s, float semitones) noexcept
{
    if (s >= 0 && s < kNumStrings)
        expr[(size_t) s].bendTarget = semitones;
}

void BassEngine::setNoteBend (int midiNote, float semitones) noexcept
{
    setStringBend (stringOfNote (midiNote), semitones);
}

void BassEngine::setStringVibrato (int s, float amount) noexcept
{
    if (s >= 0 && s < kNumStrings)
        expr[(size_t) s].vibTarget = std::clamp (amount, 0.0f, 1.0f);
}

void BassEngine::setNoteVibrato (int midiNote, float amount) noexcept
{
    setStringVibrato (stringOfNote (midiNote), amount);
}

void BassEngine::noteOn (int midiNote, float velocity, const NoteOptions& options) noexcept
{
    velocity = std::clamp (velocity, 0.0f, 1.0f);
    if (const int ks = midimap::keyswitchArticulation (midiNote, params.fiveString); ks >= 0)
    {
        articulation = (Articulation) ks;
        return;
    }
    if (midiNote >= midimap::kHandSlapFirst && midiNote <= midimap::kHandSlapLast)
    {
        handSlap (midimap::handPartForNote (midiNote), velocity);
        return;
    }
    if (midiNote >= midimap::kKnockFirst && midiNote <= midimap::kKnockLast)
    {
        bodyKnock ((Knock) (midiNote - midimap::kKnockFirst), velocity);
        return;
    }

    // Harmonics: a natural harmonic of an open string where one fits the
    // note, else an artificial one (stopped an octave lower, touched halfway).
    HarmonicPlan hp;
    if (options.harmonic || params.harmonics)
        hp = planHarmonic (midiNote, options.forcedString);
    const bool harmonic = hp.partial > 0;
    const int stopNote = harmonic ? hp.stopNote : midiNote;

    std::array<StringState, kNumStrings> states;
    for (size_t i = 0; i < states.size(); ++i)
        states[i] = { heldNote[i], heldSince[i] };
    const auto window = (int64_t) (params.chordWindow * sampleRate);
    const int forced = harmonic && hp.string >= 0 ? hp.string : options.forcedString;
    // Below the open E, with the extension: the E string, stopped by the machine.
    const bool extension = params.lowExtension && ! params.fiveString && stopNote < kOpenStringMidi[0]
                           && stopNote >= kOpenStringMidi[0] - kExtensionSemitones;
    // (An artificial harmonic is stopped an octave below: a held note there is not its string.)
    const int s = extension ? 0 : allocator.allocate (stopNote, params.allocation, forced, states, now, window, stopNote == midiNote);
    if (s < 0)
        return;
    const auto si = (size_t) s;
    // The machine's fingers move when the E string goes to another extension note or back:
    // a mechanical clack, and no slide or hammer across the nut.
    bool gateMoves = false;
    if (s == 0 && params.lowExtension && ! params.fiveString)
    {
        const int stop = extension ? stopNote - kOpenStringMidi[0] : 0;
        gateMoves = stop != gateStop;
        if (gateMoves)
        {
            bursts.trigger (kGateClack, kGateLevel * params.hammerNoise);
            gateStop = stop;
            sympathetic.configure (0, agedMaterial, params.a4Hz, extensionStop()); // rests there now
        }
    }

    if (params.mode == EngineMode::eco)
    {
        const Articulation ecoArt = options.articulation >= 0 && options.articulation < (int) Articulation::count
                                        ? (Articulation) options.articulation
                                        : articulation;
        const auto& m = getMaterial (params.material);
        const float zString = m.tension[si] / (2.0f * kScaleLength * (float) midiToHz (kOpenStringMidi[si], params.a4Hz));
        if (isBowed (ecoArt))
        {
            // Bowed (the waveguide bowed string): a slur keeps the bow, else a new stroke.
            const int from = heldNote[si];
            const bool slur = (ecoArt == Articulation::arco || ecoArt == Articulation::tremolo) && bows[si].held
                              && slurFits (bows[si], ecoArt) && from >= 0 && from != midiNote;
            ecoSemis[si] = (float) (midiNote - kOpenStringMidi[si]);
            const float lengthRatio = std::exp2 (-ecoSemis[si] / 12.0f);
            const float contact = std::max (0.015f, params.bowPosition * std::pow (lengthRatio, kBowFollow));
            eco[si].release();
            ecoBowed[si].setNote ((float) midiToHz (midiNote, params.a4Hz), zString, ecoString.t60Seconds,
                                  ecoString.brightness, contact / (kScaleLength * lengthRatio));
            heldNote[si] = midiNote;
            heldSince[si] = now;
            if (! slur)
                startBow (si, velocity, ecoArt);
            return;
        }
        if (bows[si].held || bows[si].force > 0.0f || bows[si].bouncesLeft > 0)
        {
            // A pluck on a bowed string: the bow leaves it and the hand stops it.
            bows[si] = {};
            ecoBowed[si].setBow (0.0f, 0.0f, 0.0f);
            ecoBowed[si].release (0.03f);
        }
        // Harder plucks: louder, and a narrower effective contact (brighter attack).
        float amplitude = 0.1f + 0.9f * std::pow (velocity, 1.5f);
        float widthScale = 1.3f - 0.9f * velocity;
        // The finger lets go as in the Standard engine: slowly when soft, so soft notes are darker.
        float releaseTime = makeExcitation (ecoArt, std::max (velocity, 0.05f), params.exciter).pluck.releaseTime;
        // No fingerboard to snap against here: only the extra weight of a pulled string.
        if (ecoArt == Articulation::slap || ecoArt == Articulation::snap)
            amplitude = kEcoSlapFloor + amplitude * (ecoArt == Articulation::snap ? kEcoSnapWeight : kEcoSlapWeight);
        if (harmonic)
        {
            // Harmonic (Eco): no touching finger in this string model; a soft, pure pluck at
            // the harmonic's pitch, on the string the Standard engine would use.
            amplitude *= kEcoHarmonicAmplitude;
            widthScale = kEcoHarmonicWidth;
            releaseTime = 0.0f; // the wide contact alone sets its tone
        }
        else if (ecoArt == Articulation::colLegno)
        {
            // Col legno: the stick strikes the string, a small, narrow kick, and its click.
            amplitude *= kEcoStickAmplitude;
            widthScale = kEcoStickWidth;
            releaseTime = 0.0f; // a stick, not a finger
            bursts.trigger (kStickClick, kStickLevel * (0.3f + 0.7f * velocity));
        }
        eco[si].pluck ((float) midiToHz (midiNote, params.a4Hz), amplitude, widthScale, releaseTime);
        heldNote[si] = midiNote;
        heldSince[si] = now;
        return;
    }

    auto& str = hybrid[si];
    auto& e = expr[si];
    auto setup = makeSetup (s, stopNote);
    setup.contactStiffnessScale *= options.variation.stiffness;
    noteStiffness[si] = options.variation.stiffness;
    // A note after a harmonic is a fresh note: the finger only touched, it stopped nothing.
    const bool afterHarmonic = touchHold[si] != 0 || harmonicHeld[si];
    harmonicHeld[si] = harmonic; // still a harmonic once its touch has lifted: the string is open
    if (! harmonic && touchHold[si] != 0)
    {
        touchHold[si] = 0;
        str.setTouch (0.5f, kTouchWidth, 0.0f);
    }

    Articulation art = options.articulation >= 0 && options.articulation < (int) Articulation::count
                           ? (Articulation) options.articulation
                           : articulation;
    const int from = heldNote[si];
    // A harmonic is always a fresh note: the touching finger cannot slide or hammer.
    const bool held = ! harmonic && ! afterHarmonic && ! extension && ! gateMoves && from >= 0 && from != midiNote && str.isActive()
                      && muteSigma[si] == 0.0f;
    if ((art == Articulation::arco || art == Articulation::tremolo) && held && bows[si].held && slurFits (bows[si], art))
    {
        // Slur: the bow keeps going, only the left hand moves. The new note has to catch
        // again, so the bow's weight comes back until it does.
        auto& b = bows[si];
        b.ease = 1.0f;
        b.wasStuck = true;
        b.sinceSlip = b.steadySlips = 0;
        b.period = 0.0f;
        heldNote[si] = midiNote;
        heldSince[si] = now;
        e.scoop = e.scoopStep = 0.0f;
        e.bendTarget = e.bend = options.bend; // the new note's own bend (MPE), at once
        const bool slide = params.legatoStyle == LegatoStyle::slide
                           || (params.legatoStyle == LegatoStyle::autoStyle
                               && std::abs (midiNote - from) > (int) std::lround (params.hammerMaxInterval));
        str.setStop (setup, slide ? params.glideTime : 0.0f);
        if (! slide)
            e.slidePos = stopFromNut (str.currentSemitones() + globalBend + e.bend + e.scoop - e.fall);
        return;
    }
    auto style = params.legatoStyle;
    if (style == LegatoStyle::autoStyle)
        style = std::abs (midiNote - from) <= (int) std::lround (params.hammerMaxInterval) ? LegatoStyle::hammer
                                                                                            : LegatoStyle::slide;
    // Hammer-ons and slides are left-hand moves under a plucked note; a bowed, spiccato or
    // col legno note (or a pluck on a string the bow is drawing) is a new right-hand note.
    const bool plucked = ! isBowed (art) && art != Articulation::colLegno && ! bows[si].held;
    const bool legato = held && plucked && (style == LegatoStyle::hammer || params.glideTime > 0.0f);
    heldNote[si] = midiNote;
    heldSince[si] = now;
    e.fall = e.fallStep = 0.0f;
    e.falling = false;
    if (legato)
    {
        // The left hand moves; the right hand does not pluck again. The new note has its own
        // bend (MPE) from the start.
        e.scoop = e.scoopStep = 0.0f;
        e.bendTarget = e.bend = options.bend;
        legatoMove (si, from, midiNote, velocity, setup);
        return;
    }

    // A new right-hand note: expression starts afresh.
    e.age = 0;
    e.lfoPhase = 0.0f;
    e.lfoRate = options.variation.vibratoRate;
    e.bendTarget = e.bend = options.bend;
    e.velocity = velocity;
    if (options.scoop && params.scoopSemitones > 0.0f)
    {
        e.scoop = -params.scoopSemitones;
        e.scoopStep = params.scoopSemitones / std::max (1.0f, params.scoopTime * (float) sampleRate);
    }
    else
        e.scoop = e.scoopStep = 0.0f;
    str.setPitchOffset (globalBend + e.bend + e.scoop);
    str.setStop (setup, 0.0f);
    e.slidePos = stopFromNut (str.soundingSemitones());
    e.slideSpeed = 0.0f;

    // The touch: a node of the partial, nearest the nut, on the stopped length.
    const float stopped = kScaleLength * std::exp2 (-(float) (stopNote - kOpenStringMidi[si]) / 12.0f);
    if (harmonic)
    {
        const auto& m = getMaterial (params.material);
        const float c = 2.0f * kScaleLength * (float) midiToHz (kOpenStringMidi[si], params.a4Hz);
        const float x = stopped * (1.0f - 1.0f / (float) hp.partial);
        const bool sustained = art == Articulation::arco || art == Articulation::tremolo;
        str.setTouch (x, kTouchWidth, (sustained ? kTouchResistanceBowed : kTouchResistance) * m.tension[si] / c);
        touchHold[si] = sustained ? kTouchSustained : std::max (1, (int) (kTouchHold * sampleRate));
    }

    // A hand slap still under way on this string stops: its hand would mute the new note.
    if (pulses[si].active)
    {
        pulses[si] = {};
        str.setExternalForce (0.3f, 0.08f, 0.0f);
    }
    if (isBowed (art))
    {
        muteSigma[si] = 0.0f;
        handMuted[si] = false;
        str.setMute (0.0f);
        e.restIn = -1;
        startBow (si, velocity, art);
        bows[si].partial = harmonic ? hp.partial : 1;
        return;
    }
    if ((art == Articulation::pizz || art == Articulation::thumb) && velocity < params.ghostThreshold)
        art = Articulation::ghost;
    auto ex = params.exciter;
    ex.pluckPosition *= options.variation.position;
    if (options.position > 0.0f)
        ex.pluckPosition = options.position;
    ex.fingerWidth *= options.variation.width;
    ex.releaseTime *= options.variation.release;
    ex.pullHeight *= options.variation.pull;
    auto exc = makeExcitation (art, std::max (velocity, 0.05f), ex);
    if (harmonic)
    {
        // Pluck (or slap, snap, thumb) at the antinode of the partial nearest the technique's
        // own place, where it speaks best (after makeExcitation, which sets some places itself).
        const float seg = stopped / (float) hp.partial;
        const float k = std::clamp (std::floor (exc.pluck.position / seg), 0.0f, (float) hp.partial - 1.0f);
        exc.pluck.position = (k + 0.5f) * seg;
    }

    // A pizz on a bowed string: the bow leaves it at once.
    if (bows[si].held || bows[si].force > 0.0f || bows[si].bouncesLeft > 0)
    {
        bows[si] = {};
        str.setBow (params.bowPosition, kBowWidth, 0.0f, 0.0f, 0.0f);
    }
    muteSigma[si] = 0.0f;
    handMuted[si] = false;
    str.setMute (0.0f);
    if (art == Articulation::colLegno)
    {
        // Col legno battuto: the stick bounces off the string at the bow's contact point.
        auto& p = pulses[si];
        const float lengthRatio = std::exp2 (-str.soundingSemitones() / 12.0f);
        p.active = true;
        p.pos = 0;
        p.length = std::max (2, (int) (kStickContact * sampleRate));
        p.peak = kStickForceMin + (kStickForceMax - kStickForceMin) * velocity;
        p.position = std::max (0.015f, params.bowPosition * std::pow (lengthRatio, kBowFollow));
        p.width = kStickWidth;
        p.muteAt = -1;
        p.muteSigma = 0.0f;
        bursts.trigger (kStickClick, kStickLevel * (0.3f + 0.7f * velocity));
        e.restIn = -1;
        return;
    }
    // The pulled string pushes on the bridge before it is let go: pre-charge the body. (On the
    // grid first: a modal string moved there is D steps on, which is not part of the step.)
    str.prepareExcitation();
    const float before = str.staticBridgeDrive();
    str.pluck (exc.pluck, 1.0f);
    const float step = str.staticBridgeDrive() - before;
    body.primeDelta (step);
    pickups.primeDelta (step);
    if (exc.muteSigma > 0.0f)
        raiseMute (si, exc.muteSigma);

    // Rest stroke: a finger pluck follows through onto the next lower string.
    if ((art == Articulation::pizz || art == Articulation::thumb || art == Articulation::ghost) && lowerString (s) >= 0
        && params.followThrough > 0.0f)
    {
        e.restIn = (int) (kRestDelay * sampleRate);
        e.restLevel = kRestLevel * params.followThrough * velocity;
    }
    else
        e.restIn = -1;
}

BassEngine::HarmonicPlan BassEngine::planHarmonic (int midiNote, int forcedString) const noexcept
{
    HarmonicPlan best;
    int bestScore = 1 << 20;
    for (int s = 0; s < kNumStrings; ++s)
    {
        if ((forcedString >= 0 && s != forcedString) || (s == kLowBString && ! params.fiveString))
            continue;
        for (int rank = 0; rank < (int) std::size (kHarmonicPartials); ++rank)
        {
            const int n = kHarmonicPartials[rank];
            const float pitch = (float) kOpenStringMidi[(size_t) s] + 12.0f * std::log2 ((float) n);
            if (std::abs (pitch - (float) midiNote) > kHarmonicTolerance)
                continue;
            // Low partials speak best; a free string beats one that is sounding another note.
            const bool busy = heldNote[(size_t) s] >= 0 && heldNote[(size_t) s] != midiNote;
            const int score = rank + (busy ? 10 : 0);
            if (score < bestScore)
            {
                bestScore = score;
                best = { s, kOpenStringMidi[(size_t) s], n };
            }
        }
    }
    if (best.partial > 0)
        return best;
    // Artificial: stop an octave below and touch halfway along the stopped length.
    const int stop = midiNote - 12;
    for (int s = 0; s < kNumStrings; ++s)
        if ((forcedString < 0 || s == forcedString) && StringAllocator::playableOn (stop, s, params.fiveString))
            return { -1, stop, 2 };
    return {};
}

void BassEngine::legatoMove (size_t s, int fromNote, int toNote, float velocity, const StringSetup& setup) noexcept
{
    auto& str = hybrid[s];
    auto style = params.legatoStyle;
    if (style == LegatoStyle::autoStyle)
        style = std::abs (toNote - fromNote) <= (int) std::lround (params.hammerMaxInterval) ? LegatoStyle::hammer
                                                                                              : LegatoStyle::slide;
    if (style == LegatoStyle::slide)
    {
        str.setStop (setup, params.glideTime);
        return;
    }

    str.setStop (setup, 0.0f);
    auto& e = expr[s];
    e.slidePos = stopFromNut (str.currentSemitones() + globalBend + e.bend + e.scoop - e.fall); // a jump, not a slide
    const float open = (float) kOpenStringMidi[s];
    PluckParams p;
    p.retain = 1.0f; // the string keeps vibrating; the finger adds a little
    if (toNote > fromNote)
    {
        // Hammer-on: the finger lands on the string just behind the new stop. Near the stop
        // the string lies almost on the board, so its vertical push is mostly stopped by the
        // board: what sounds is the sideways part of the blow [est].
        const float length = kScaleLength * std::exp2 (-((float) toNote - open) / 12.0f);
        p.position = length - 0.015f;
        p.width = 0.012f;
        p.releaseTime = 0.0005f;
        p.amplitude = kHammerAmplitude * (0.3f + 0.7f * velocity);
        p.verticalFraction = 0.2f;
        bursts.trigger (kHammerTap, kTapLevel * params.hammerNoise * (0.3f + 0.7f * velocity));
    }
    else
    {
        // Pull-off: the leaving finger plucks the string sideways at the old stop.
        const float length = kScaleLength * std::exp2 (-((float) fromNote - open) / 12.0f);
        p.position = length - 0.01f;
        p.width = 0.01f;
        p.releaseTime = 0.002f;
        p.amplitude = kPullAmplitude * (0.3f + 0.7f * velocity);
        p.verticalFraction = 0.1f;
        bursts.trigger (kPullFlick, kTapLevel * params.hammerNoise * 0.5f * (0.3f + 0.7f * velocity));
    }
    str.prepareExcitation();
    const float before = str.staticBridgeDrive();
    str.pluck (p, 1.0f);
    const float step = str.staticBridgeDrive() - before;
    body.primeDelta (step);
    pickups.primeDelta (step);
}

void BassEngine::cancelBounces (Bow& b) noexcept
{
    // A ricochet stopped while the bow is in the air: it is off the string, so nothing will
    // update it again; leave it at rest rather than frozen mid-swing.
    if (b.airborne() && b.force <= 0.0f)
        b.speed = 0.0f;
    b.bouncesLeft = b.bounceIn = 0;
}

void BassEngine::startBow (size_t s, float velocity, Articulation art) noexcept
{
    // A new stroke: the bow changes direction (down, up, down …). If it is still moving the
    // other way it slows through zero first, which is the audible bow change.
    auto& b = bows[s];
    // One bow draws a double stop: strings that start within the chord window share the
    // stroke's direction; a string already in this stroke, or a note after the window, is a
    // new stroke.
    const unsigned bit = 1u << s;
    const bool chord = strokeStartedAt >= 0 && now - strokeStartedAt <= (int64_t) (params.chordWindow * sampleRate)
                       && (strokeStrings & bit) == 0;
    if (chord)
        strokeStrings |= bit;
    else
    {
        bowDir = -bowDir;
        strokeStartedAt = now;
        strokeStrings = bit;
    }
    b.held = true;
    b.dir = bowDir;
    b.dyn = 0.12f + 0.88f * velocity;
    b.partial = 1;
    b.strokeLeft = -1;
    b.flipPeriod = b.flipIn = 0;
    b.bouncesLeft = b.bounceIn = 0;
    b.ease = 1.0f;
    b.wasStuck = true;
    b.sinceSlip = b.steadySlips = 0;
    b.period = 0.0f;
    b.speedScale = 1.0f;
    b.quickLift = false;
    // The bow presses, then draws with constant acceleration (Guettler's attacks); harder
    // accents accelerate faster. Speed reaches its target after `attack` seconds.
    float attack = std::max (0.005f, params.bowAttack * (1.6f - 1.2f * velocity));
    const float fs = (float) sampleRate;
    if (art == Articulation::spiccato)
    {
        // Dropped from the air: a fast, short stroke, then the bow bounces off and the string
        // rings on until the note ends.
        attack = kSpiccatoAttack;
        b.strokeLeft = (int) ((kSpiccatoLongest + (kSpiccatoShortest - kSpiccatoLongest) * velocity) * fs);
        b.quickLift = true;
        const int bounces = std::clamp (params.ricochetBounces, 0, 8);
        if (bounces >= 2)
        {
            // Ricochet: a thrown stroke, the first contact as short as the bounces.
            b.strokeLeft = (int) (kRicochetContact * fs);
            b.bouncesLeft = bounces - 1;
            b.bounceGap = kRicochetGap;
        }
    }
    else if (art == Articulation::tremolo)
    {
        // Short strokes back and forth at the tremolo rate, from the wrist.
        attack = kTremoloAttack;
        b.speedScale = kTremoloSpeed;
        b.flipPeriod = std::max (1, (int) (fs / std::clamp (params.tremoloRate, 1.0f, 40.0f)));
        b.flipIn = b.flipPeriod;
    }
    b.accel = 1.0f / (attack * fs);
    b.impedance = stringImpedance (s);
}

float BassEngine::stringImpedance (size_t s) const noexcept
{
    // Z = T / c, with c = 2 L f of the open string.
    const auto& m = getMaterial (params.material);
    return m.tension[s] / (2.0f * kScaleLength * (float) midiToHz (kOpenStringMidi[s], params.a4Hz));
}

void BassEngine::updateBow (size_t s) noexcept
{
    auto& b = bows[s];
    auto& str = hybrid[s];
    const bool ecoMode = params.mode == EngineMode::eco;
    if (b.held && b.strokeLeft >= 0 && b.strokeLeft-- == 0)
    {
        b.held = false; // spiccato: the bow bounces off
        if (b.bouncesLeft > 0)
            b.bounceIn = std::max (1, (int) (b.bounceGap * sampleRate));
    }
    if (! b.held && b.bouncesLeft > 0 && b.bounceIn > 0 && --b.bounceIn == 0)
    {
        // Ricochet: the bow lands again, in the same direction, a little lighter and sooner.
        --b.bouncesLeft;
        b.held = true;
        b.strokeLeft = (int) (kRicochetContact * sampleRate);
        b.dyn *= kRicochetDecay;
        b.bounceGap *= kRicochetDecay;
    }
    if (b.held && b.flipPeriod > 0 && --b.flipIn <= 0)
    {
        b.dir = -b.dir; // tremolo: the next short stroke
        b.flipIn = b.flipPeriod;
    }
    const float target = b.held ? b.dir * b.speedScale * (kMinBowSpeed + (kMaxBowSpeed - kMinBowSpeed) * b.dyn * bowExpr)
                                : 0.0f;
    if (b.held)
    {
        // Low notes (Standard engine): a slower start, in proportion to the pitch below
        // kAttackRefHz. The Eco waveguide settled worse with it.
        float step = std::max (std::abs (target), kMinBowSpeed) * b.accel;
        if (! ecoMode && b.flipPeriod == 0) // not for tremolo: its strokes are too short
        {
            const float f = (float) midiToHz (kOpenStringMidi[s], params.a4Hz) * std::exp2 (str.soundingSemitones() / 12.0f)
                            * (float) b.partial; // a harmonic speaks at its own pitch
            step *= std::clamp (f / kAttackRefHz, 0.25f, 1.0f);
        }
        b.speed += std::clamp (target - b.speed, -step, step);
    }
    else if (! b.airborne()) // a ricochet bow keeps travelling between bounces
        b.speed += (b.quickLift ? bowForceCoef : bowLiftCoef) * (target - b.speed);
    // In high positions the player moves the bow towards the bridge, keeping β (contact
    // point / sounding length) from growing as fast as the string shortens [est].
    const float lengthRatio = std::exp2 (-(ecoMode ? ecoSemis[s] : str.soundingSemitones()) / 12.0f);
    const float contact = std::max (0.015f, params.bowPosition * std::pow (lengthRatio, kBowFollow));
    float forceTarget = 0.0f;
    if (b.held)
    {
        // Schelleng's maximum bow force for Helmholtz motion, F = 2 Z v / (β (μs − μd)), at
        // the speed the stroke is heading for: the bow presses before it moves. With the
        // constant acceleration this settled fastest of the attacks tried (docs/design/arco.md).
        b.beta = std::clamp (contact * (float) b.partial / (kScaleLength * lengthRatio), 0.02f, 0.5f);
        const float fMax = 2.0f * b.impedance * std::abs (target)
                           / (b.beta * (BowFriction::kMuStatic - BowFriction::kMuDynamic));
        const float pressure = b.flipPeriod > 0 ? std::min (1.0f, params.bowPressure * kTremoloPressure) : params.bowPressure;
        // Once the bow is up to speed the player lightens it a little: full weight helps
        // the attack catch, and less near the force limit keeps the sustain from going flat.
        // Only once Helmholtz motion has formed: easing off during a rough attack can keep a
        // loud low note from catching for a second.
        if (! ecoMode && b.flipPeriod == 0 && b.strokeLeft < 0)
        {
            const bool stuck = str.horizontal().bowStuck();
            ++b.sinceSlip;
            if (b.wasStuck && ! stuck)
            {
                const float f = (float) midiToHz (kOpenStringMidi[s] + str.soundingSemitones(), params.a4Hz) * (float) b.partial;
                b.period = (float) sampleRate / f;
                b.steadySlips = std::abs ((float) b.sinceSlip - b.period) < kSteadySlipTolerance * b.period ? b.steadySlips + 1 : 0;
                b.sinceSlip = 0;
            }
            else if (b.period > 0.0f && (float) b.sinceSlip > (1.0f + kSteadySlipTolerance) * b.period)
                b.steadySlips = 0; // no slip when one was due: the motion has broken down
            b.wasStuck = stuck;
            // Lighter once Helmholtz motion holds; full weight again if it breaks down.
            const bool steady = b.steadySlips >= kSteadySlips && std::abs (b.speed - target) < 0.05f * std::abs (target);
            b.ease += easeCoef * ((steady ? kSustainEase : 1.0f) - b.ease);
        }
        forceTarget = pressure * b.ease * fMax;
    }
    const float forceCoef = b.held ? bowForceCoef : b.bouncesLeft > 0 ? bowBounceCoef : b.quickLift ? bowForceCoef : bowLiftCoef;
    b.force += forceCoef * (forceTarget - b.force);
    if (! b.held && b.force < 0.01f)
    {
        b.force = 0.0f;
        if (touchHold[s] == kTouchUntilBowLeaves)
        {
            touchHold[s] = 0;
            str.setTouch (0.5f, kTouchWidth, 0.0f);
        }
        if (! b.airborne())
            b.speed = 0.0f;
    }
    if (ecoMode)
        ecoBowed[s].setBow (b.force, b.speed, params.rosinNoise);
    else
        str.setBow (contact, kBowWidth, b.force, b.speed, params.rosinNoise);
}

void BassEngine::updateExpression (size_t s) noexcept
{
    auto& e = expr[s];
    auto& str = hybrid[s];
    const float fs = (float) sampleRate;
    e.bend += bendCoef * (e.bendTarget - e.bend);
    e.vib += vibCoef * (e.vibTarget - e.vib);
    if (e.scoopStep != 0.0f)
    {
        e.scoop += e.scoopStep;
        if (e.scoop >= 0.0f)
            e.scoop = e.scoopStep = 0.0f;
    }
    if (e.falling)
    {
        e.fall += e.fallStep;
        if (e.fall >= e.fallTarget)
        {
            e.fall = e.fallTarget;
            e.falling = false;
            raiseMute (s, 6.9078f / std::max (params.releaseMuteT60, 0.01f));
        }
    }
    // The finger slides with the stop, scoops, falls and bends (not with vibrato: it rocks).
    const float slideSemis = str.currentSemitones() + globalBend + e.bend + e.scoop - e.fall;
    float offset = globalBend + e.bend + e.scoop - e.fall;

    const float amount = std::max (globalVibrato, e.vib);
    if (amount > 1.0e-4f && params.vibratoDepth > 0.0f)
    {
        const float t = (float) e.age / fs - params.vibratoDelay;
        const float env = std::clamp (t / 0.3f, 0.0f, 1.0f);
        if (env > 0.0f)
            offset += 0.01f * params.vibratoDepth * amount * env * std::sin (e.lfoPhase);
        e.lfoPhase += 6.2831853f * params.vibratoRate * e.lfoRate / fs;
        if (e.lfoPhase > 6.2831853f)
            e.lfoPhase -= 6.2831853f;
    }
    str.setPitchOffset (offset);
    ++e.age;

    const float x = stopFromNut (slideSemis);
    e.slideSpeed += speedCoef * ((x - e.slidePos) * fs - e.slideSpeed);
    e.slidePos = x;
}

void BassEngine::handSlap (HandPart part, float velocity) noexcept
{
    if (params.mode != EngineMode::standard)
        return;
    ++handSlaps;
    velocity = std::clamp (velocity, 0.0f, 1.0f);
    const auto spec = handSlapSpec (part);
    for (size_t si = 0; si < pulses.size(); ++si)
    {
        if ((int) si == kLowBString && ! params.fiveString)
            continue; // no low B fitted: nothing there to slap
        // A free, quiet string is open (the finger left it), whatever note it last played; on
        // the E string, at the extension's stop if its machine still holds one.
        if (heldNote[si] < 0 && ! hybrid[si].isActive())
        {
            const bool gate = si == 0 && params.lowExtension && ! params.fiveString;
            hybrid[si].setStop (makeSetup ((int) si, kOpenStringMidi[si] + (gate ? gateStop : 0)), 0.0f);
            auto& e = expr[si];
            e.slidePos = stopFromNut (hybrid[si].soundingSemitones()); // not a slide: no squeak
            e.slideSpeed = 0.0f;
        }
        auto& p = pulses[si];
        p.active = true;
        p.pos = 0;
        p.length = std::max (1, (int) (spec.duration * sampleRate));
        p.peak = spec.forceMin + (spec.forceMax - spec.forceMin) * velocity;
        p.position = spec.position;
        p.width = spec.width;
        p.muteAt = params.handSlapMute > 0.0f ? (int) (spec.muteDelay * sampleRate) : -1;
        p.muteSigma = params.handSlapMute * 6.9078f / spec.muteT60;
    }
    clack.trigger (spec, 0.3f + 0.7f * velocity);
}

namespace
{
    // Body knocks [est]: force on the body (half-sine: s, N at velocity 0 … 1) and the
    // contact noise of skin and wood.
    struct KnockSpec
    {
        float duration, forceMin, forceMax;
        NoiseBursts::Spec noise;
        float noiseLevel;
    };
    const KnockSpec kKnocks[3] = {
        { 0.0012f, 1.5f, 10.0f, { 2200.0f, 1.0f, 0.004f, 0.0f, 0.0f, 0.01f }, 0.5f },     // knuckle
        { 0.006f, 2.0f, 11.0f, { 500.0f, 0.7f, 0.01f, 90.0f, 1.0f, 0.02f }, 0.4f },       // palm
        { 0.0006f, 1.2f, 6.0f, { 4500.0f, 1.5f, 0.002f, 0.0f, 0.0f, 0.01f }, 0.35f },     // fingertip
    };
}

void BassEngine::bodyKnock (Knock kind, float velocity) noexcept
{
    if (params.mode != EngineMode::standard)
        return;
    velocity = std::clamp (velocity, 0.0f, 1.0f);
    const auto& k = kKnocks[(size_t) kind];
    knock.pos = 0;
    knock.length = std::max (2, (int) (k.duration * sampleRate));
    knock.peak = k.forceMin + (k.forceMax - k.forceMin) * velocity;
    bursts.trigger (k.noise, k.noiseLevel * (0.3f + 0.7f * velocity));
}

void BassEngine::noteOff (int midiNote, bool fall) noexcept
{
    for (size_t s = 0; s < heldNote.size(); ++s)
    {
        if (heldNote[s] != midiNote)
            continue;
        heldNote[s] = -1;
        bows[s].held = false;
        cancelBounces (bows[s]);
        harmonicHeld[s] = false;
        if (touchHold[s] == kTouchSustained && bows[s].force > 0.0f && params.mode == EngineMode::standard)
            touchHold[s] = kTouchUntilBowLeaves; // a bowed harmonic: the finger stays while the bow lifts
        else if (touchHold[s] != 0)
        {
            touchHold[s] = 0;
            hybrid[s].setTouch (0.5f, kTouchWidth, 0.0f);
        }
        if (params.mode == EngineMode::eco)
        {
            eco[s].release();
            ecoBowed[s].release (params.string.releaseT60);
            continue;
        }
        auto& e = expr[s];
        const bool stopped = hybrid[s].currentSemitones() > 0.5f;
        if (fall && stopped && params.fallSemitones > 0.0f && hybrid[s].isActive() && muteSigma[s] == 0.0f)
        {
            // Fall-off: the finger slides down (no further than the nut), then lets go
            // (updateExpression mutes at the end). An open string has no finger to slide.
            e.falling = true;
            e.fallTarget = std::min (params.fallSemitones, hybrid[s].currentSemitones());
            e.fallStep = params.fallSemitones / std::max (1.0f, params.fallTime * (float) sampleRate);
            continue;
        }
        raiseMute (s, 6.9078f / std::max (params.releaseMuteT60, 0.01f));
        if (hybrid[s].isActive())
            bursts.trigger (kFingerLift, kReleaseLevel * params.releaseNoise * std::sqrt (e.velocity) * (stopped ? 1.0f : 0.5f));
    }
}

void BassEngine::allNotesOff() noexcept
{
    for (size_t s = 0; s < heldNote.size(); ++s)
    {
        eco[s].release();
        ecoBowed[s].release (0.05f);
        raiseMute (s, 6.9078f / 0.05f);
        handMuted[s] = true;
        heldNote[s] = -1;
        bows[s].held = false;
        cancelBounces (bows[s]);
        touchHold[s] = 0;
        harmonicHeld[s] = false;
        hybrid[s].setTouch (0.5f, kTouchWidth, 0.0f);
        expr[s].falling = false;
        expr[s].restIn = -1;
        if (pulses[s].active) // a strike or hand slap under way stops pushing
        {
            pulses[s] = {};
            hybrid[s].setExternalForce (0.3f, 0.08f, 0.0f);
        }
    }
    knock = {};
}

void BassEngine::render (float* out, int numSamples, const StemOutputs& stemOut) noexcept
{
    ScopedFlushDenormals ftz;
    const float g = params.outputGain;
    if (params.mode == EngineMode::eco)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            float sum = 0.0f, bowed = 0.0f;
            bowExpr += vibCoef * (bowExprTarget - bowExpr);
            for (size_t s = 0; s < eco.size(); ++s)
            {
                sum += eco[s].processSample();
                if (bows[s].held || bows[s].force > 0.0f || bows[s].airborne())
                    updateBow (s);
                bowed += ecoBowed[s].processSample();
            }
            sum = sum * kEcoPluckGain + bowed * kEcoBowGain + kBurstGain * bursts.process();
            out[i] = limitOutput (preamp.process (sum) * g);
            if (stemOut.mic != nullptr)
                stemOut.mic[i] = limitOutput (sum * g);
            for (float* p : { stemOut.piezo, stemOut.magnetic, stemOut.fingerboard })
                if (p != nullptr)
                    p[i] = 0.0f;
        }
        now += numSamples;
        return;
    }

    pickups.setStemsWanted ({ stemOut.piezo != nullptr, stemOut.magnetic != nullptr, stemOut.fingerboard != nullptr });
    // The coil hears steel far better than gut: that sensitivity is part of the stem too.
    const float gMag = g * kMagneticSensitivity[(size_t) params.material];
    const float gc = kClackGain * params.handSlapLevel;
    constexpr float pi = 3.14159265358979f;
    const auto mat = (size_t) params.material;
    const float squeakLevel = kSqueakLevel[mat] * params.slideNoise;
    for (int i = 0; i < numSamples; ++i, ++now)
    {
        globalBend += bendCoef * (globalBendTarget - globalBend);
        globalVibrato += vibCoef * (globalVibratoTarget - globalVibrato);
        bowExpr += vibCoef * (bowExprTarget - bowExpr);
        float drive = 0.0f, contact = 0.0f, velocity = 0.0f, hands = 0.0f;
        for (size_t s = 0; s < hybrid.size(); ++s)
        {
            auto& str = hybrid[s];
            auto& p = pulses[s];
            if (p.active)
            {
                // Half-sine palm push towards the board, then the hand stays and mutes.
                const float f = p.pos < p.length ? p.peak * std::sin (pi * (float) p.pos / (float) p.length) : 0.0f;
                str.setExternalForce (p.position, p.width, -f);
                if (p.pos == p.muteAt)
                {
                    raiseMute (s, p.muteSigma);
                    handMuted[s] = true;
                }
                ++p.pos;
                if (p.pos > p.length && p.pos > p.muteAt)
                    p.active = false;
            }
            auto& e = expr[s];
            if (e.restIn >= 0 && e.restIn-- == 0)
            {
                // The plucking finger comes to rest on the next lower string (if there still is
                // one: Five Strings may have been switched off since the pluck).
                const int lower = lowerString ((int) s);
                if (lower >= 0)
                {
                    const auto t = (size_t) lower;
                    if (heldNote[t] < 0)
                    {
                        raiseMute (t, 6.9078f / 0.08f);
                        handMuted[t] = true;
                    }
                    bursts.trigger (kRestThump, e.restLevel);
                }
            }
            if (bows[s].held || bows[s].force > 0.0f || bows[s].airborne())
                updateBow (s);
            if (touchHold[s] > 0 && --touchHold[s] == 0)
                str.setTouch (0.5f, kTouchWidth, 0.0f); // the finger leaves; the harmonic rings on
            // Silent strings resonate sympathetically; a sounding one is the physical model's job.
            const bool active = str.isActive();
            sympathetic.setEnabled ((int) s, ! active && ! handMuted[s]);
            if (! active)
            {
                meter[s] *= meterDecay;
                squeaks[s].setSpeed (0.0f, kWindingPitch[mat], 0.0f);
                hands += squeaks[s].process();
                continue;
            }
            updateExpression (s);
            squeaks[s].setSpeed (e.slideSpeed, kWindingPitch[mat], muteSigma[s] > 50.0f ? 0.0f : squeakLevel);
            hands += squeaks[s].process();
            str.tick();
            meter[s] = std::max (std::abs (str.bridgeDrive()), meter[s] * meterDecay);
            drive += str.bridgeDrive();
            contact += str.contactForce();
            velocity += str.pickupVelocity();
        }
        if (knock.pos < knock.length)
        {
            // A knock pushes on the body near the bridge: its modes ring, and through the
            // bridge the open strings answer.
            drive += knock.peak * std::sin (pi * (float) knock.pos / (float) knock.length);
            ++knock.pos;
        }
        drive += sympathetic.process (drive);
        const auto y = body.process (drive, contact);
        const float click = kClickCeiling * std::tanh (y.neck * kNeckScale / kClickCeiling);
        const float bodyOut = y.body * kStandardGain;
        const float slap = clack.process() * gc + kSqueakGain * hands + kBurstGain * bursts.process();

        PickupInputs in;
        in.mic = mic.process (bodyOut, click, slap);
        in.bodyLow = bodyOut;
        in.bridgeForce = drive;
        in.contact = contact;
        in.stringVelocity = velocity;
        in.clack = slap;
        const auto stems = pickups.processStems (in);
        const auto& lv = pickups.mixLevels();
        const float mix = lv.mic * stems.mic + lv.piezo * stems.piezo + lv.magnetic * stems.magnetic
                          + lv.fingerboard * stems.fingerboard;
        out[i] = limitOutput (preamp.process (mix) * g);
        if (stemOut.any())
        {
            if (stemOut.mic != nullptr)
                stemOut.mic[i] = limitOutput (stems.mic * g);
            if (stemOut.piezo != nullptr)
                stemOut.piezo[i] = limitOutput (stems.piezo * g);
            if (stemOut.magnetic != nullptr)
                stemOut.magnetic[i] = limitOutput (stems.magnetic * gMag);
            if (stemOut.fingerboard != nullptr)
                stemOut.fingerboard[i] = limitOutput (stems.fingerboard * g);
        }
    }
}
} // namespace ssn

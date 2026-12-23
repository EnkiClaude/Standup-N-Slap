// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ssn
{
/** Where a piezo sits (docs/design/body-pickups.md §3). All values are [est]: the voicing
    follows published descriptions of each mounting, not measurements. */
enum class PiezoType
{
    bridgeFoot,  ///< under a bridge foot: senses the force into the top; full lows, woody, dark
    bridgeWing,  ///< in the bridge wings: bridge in-plane modes dominate; punchy mids, little sub
    adjuster,    ///< in the height adjuster / string slot: close to the string force; bright, quacky
    count
};

inline const char* piezoTypeName (PiezoType t) noexcept
{
    switch (t)
    {
        case PiezoType::bridgeFoot: return "Bridge Foot";
        case PiezoType::bridgeWing: return "Bridge Wing";
        case PiezoType::adjuster:   return "Adjuster";
        case PiezoType::count:      break;
    }
    return "?";
}

/** Per-sample signals of the instrument that the pickups listen to. */
struct PickupInputs
{
    float mic = 0.0f;         ///< body radiation + neck click (+ hand-slap clack), already scaled
    float bridgeForce = 0.0f; ///< total bridge drive (N), incl. sympathetic strings
    float bodyLow = 0.0f;     ///< body output (scaled like mic, without the click), for the foot piezo
    float contact = 0.0f;     ///< fingerboard contact force (N)
    float stringVelocity = 0.0f; ///< Σ string velocity × magnetic sensitivity at the coil (m/s)
    float clack = 0.0f;       ///< hand-slap residual (scaled), heard by the fingerboard pickup too
};

struct PickupLevels
{
    float mic = 1.0f, piezo = 0.0f, magnetic = 0.0f, fingerboard = 0.0f; ///< linear
    PiezoType piezoType = PiezoType::bridgeFoot;
};

/** Pickup models and blend. Each pickup is calibrated so that, at level 1, a mezzo-forte
    pizz on the A string has about the same RMS as the microphone. */
class Pickups
{
public:
    void prepare (double fs) noexcept
    {
        const double nyq = 0.45 * fs;
        auto lim = [nyq] (double f) { return std::min (f, nyq); };
        // Bridge foot: bridge rocking resonance [est] ~ 450 Hz plus top motion; dark above 4 kHz.
        foot.hp.design (Biquad::Type::highPass, fs, 35.0, 0.7071);
        foot.eq1.design (Biquad::Type::peak, fs, 450.0, 1.4, 5.0);
        foot.eq2.design (Biquad::Type::peak, fs, 1800.0, 1.0, -3.0);
        foot.lp.design (Biquad::Type::lowPass, fs, lim (4000.0), 0.7071);
        // Bridge wing: in-plane bridge modes [est] ~ 0.9 and 2.2 kHz; little sub.
        wing.hp.design (Biquad::Type::highPass, fs, 90.0, 0.7071);
        wing.eq1.design (Biquad::Type::peak, fs, 900.0, 1.6, 9.0);
        wing.eq2.design (Biquad::Type::peak, fs, lim (2200.0), 2.0, 6.0);
        wing.lp.design (Biquad::Type::lowPass, fs, lim (7000.0), 0.7071);
        // Adjuster: near the string force; presence and air.
        adj.hp.design (Biquad::Type::highPass, fs, 60.0, 0.7071);
        adj.eq1.design (Biquad::Type::peak, fs, 320.0, 1.0, -4.0);
        adj.eq2.design (Biquad::Type::peak, fs, lim (2800.0), 1.2, 7.0);
        adj.lp.design (Biquad::Type::highShelf, fs, lim (5000.0), 0.7071, 4.0);
        // Magnetic coil: EMF ∝ string velocity; the high-impedance coil, its inductance and the
        // cable capacitance give a resonant low-pass [est]: a round, "electric" tone.
        magHp.design (Biquad::Type::highPass, fs, 40.0, 0.7071);
        magRes.design (Biquad::Type::lowPass, fs, lim (2400.0), 1.3);
        // Fingerboard pickup: the contact force (clack) plus string vibration through the neck.
        fbContactHp.design (Biquad::Type::highPass, fs, 2000.0, 0.7071);
        fbVoice.design (Biquad::Type::bandPass, fs, lim (4000.0), 1.5);
        fbNeckHp.design (Biquad::Type::highPass, fs, 70.0, 0.7071);
        fbNeckPeak.design (Biquad::Type::peak, fs, 1000.0, 1.0, 6.0);
        fbNeckLp.design (Biquad::Type::lowPass, fs, lim (3000.0), 0.7071);
        levelCoef = 1.0f - std::exp (-1.0f / (kLevelSmoothing * (float) fs));
        reset();
    }

    void reset() noexcept
    {
        for (auto* v : { &foot, &wing, &adj })
            for (auto* b : { &v->hp, &v->eq1, &v->eq2, &v->lp })
                b->reset();
        for (auto* b : { &magHp, &magRes, &fbContactHp, &fbVoice, &fbNeckHp, &fbNeckPeak, &fbNeckLp })
            b->reset();
        ranPiezo = ranMag = ranFb = false;
        cur = lv;
    }

    /** The levels glide to new values over about kLevelSmoothing (no zipper noise when
        automated); the piezo type switches at once. */
    void setLevels (const PickupLevels& l) noexcept { lv = l; }
    const PickupLevels& levels() const noexcept { return lv; }
    /** The smoothed levels the mix uses on this sample (advanced by processStems). */
    const PickupLevels& mixLevels() const noexcept { return cur; }
    void snapLevels() noexcept { cur = lv; } ///< no glide (nothing is sounding)
    static constexpr float kLevelSmoothing = 0.01f; ///< s

    /** A quasi-static step in the bridge force (see BodyModel::primeDelta): the high-passes
        at the head of each bridge-force chain absorb it so it does not thump. */
    void primeDelta (float delta) noexcept
    {
        for (auto* b : { &foot.hp, &wing.hp, &adj.hp, &fbNeckHp })
            b->primeDelta (delta);
    }

    struct Stems { float mic, piezo, magnetic, fingerboard; };

    /** All four pickups. A pickup is computed when its level is above 0 or its stem is
        wanted (setStemsWanted); otherwise it is 0 and costs nothing. */
    Stems processStems (const PickupInputs& in) noexcept
    {
        Stems s { in.mic, 0.0f, 0.0f, 0.0f };
        cur.mic += levelCoef * (lv.mic - cur.mic);
        cur.piezo += levelCoef * (lv.piezo - cur.piezo);
        cur.magnetic += levelCoef * (lv.magnetic - cur.magnetic);
        cur.fingerboard += levelCoef * (lv.fingerboard - cur.fingerboard);
        cur.piezoType = lv.piezoType;
        constexpr float kSilent = 1.0e-5f;
        // Faded out: the chain can stop (only when fading out: a low level must still rise).
        if (lv.piezo <= 0.0f && cur.piezo < kSilent)
            cur.piezo = 0.0f;
        if (lv.magnetic <= 0.0f && cur.magnetic < kSilent)
            cur.magnetic = 0.0f;
        if (lv.fingerboard <= 0.0f && cur.fingerboard < kSilent)
            cur.fingerboard = 0.0f;
        // A chain that was idle (level 0, stem not wanted, or another piezo type) starts again
        // from rest, not from the state it had when it stopped, which may be from a loud note.
        const bool onPiezo = lv.piezo > 0.0f || cur.piezo > 0.0f || want.piezo,
                   onMag = lv.magnetic > 0.0f || cur.magnetic > 0.0f || want.magnetic,
                   onFb = lv.fingerboard > 0.0f || cur.fingerboard > 0.0f || want.fingerboard;
        if (onPiezo && (! ranPiezo || lv.piezoType != ranType))
            resetChain (lv.piezoType == PiezoType::bridgeWing ? wing : lv.piezoType == PiezoType::adjuster ? adj : foot);
        if (onMag && ! ranMag)
            for (auto* b : { &magHp, &magRes })
                b->reset();
        if (onFb && ! ranFb)
            for (auto* b : { &fbContactHp, &fbVoice, &fbNeckHp, &fbNeckPeak, &fbNeckLp })
                b->reset();
        ranPiezo = onPiezo;
        ranType = lv.piezoType;
        ranMag = onMag;
        ranFb = onFb;
        if (onPiezo)
            s.piezo = piezo (in);
        if (onMag)
            s.magnetic = kMagneticGain * magRes.process (magHp.process (in.stringVelocity));
        if (onFb)
            s.fingerboard = fingerboard (in);
        return s;
    }

    float process (const PickupInputs& in) noexcept
    {
        const auto s = processStems (in);
        return cur.mic * s.mic + cur.piezo * s.piezo + cur.magnetic * s.magnetic
               + cur.fingerboard * s.fingerboard;
    }

    /** Which stems are needed whatever their level (for separate outputs). */
    struct Wanted { bool piezo = false, magnetic = false, fingerboard = false; };
    void setStemsWanted (Wanted w) noexcept { want = w; }

    // Calibration (tests/test_Body.cpp, "Pickups are calibrated to the microphone level"): the mean
    // level over pizz and slap notes on all strings matches the microphone.
    static constexpr float kPiezoGain[3] = { 0.0228f, 0.0292f, 0.0289f };
    static constexpr float kFootBodyMix = 0.35f; ///< the foot also feels the top move
    static constexpr float kMagneticGain = 0.108f;
    static constexpr float kFbContactGain = 0.03f, kFbNeckGain = 0.0294f, kFbClackGain = 0.5f;
    static constexpr float kFbClickCeiling = 0.35f, kFbStemCeiling = 0.5f;

private:
    struct Voice { Biquad hp, eq1, eq2, lp; };
    static void resetChain (Voice& v) noexcept
    {
        for (auto* b : { &v.hp, &v.eq1, &v.eq2, &v.lp })
            b->reset();
    }
    PickupLevels cur;          ///< smoothed levels
    float levelCoef = 1.0f;
    bool ranPiezo = false, ranMag = false, ranFb = false; ///< which chains ran on the last sample
    PiezoType ranType = PiezoType::bridgeFoot;

    float piezo (const PickupInputs& in) noexcept
    {
        const auto t = (size_t) lv.piezoType;
        switch (lv.piezoType)
        {
            case PiezoType::bridgeFoot:
            {
                const float x = foot.lp.process (foot.eq2.process (foot.eq1.process (foot.hp.process (in.bridgeForce))));
                return kPiezoGain[t] * x + kFootBodyMix * in.bodyLow;
            }
            case PiezoType::bridgeWing:
                return kPiezoGain[t] * wing.lp.process (wing.eq2.process (wing.eq1.process (wing.hp.process (in.bridgeForce))));
            case PiezoType::adjuster:
            case PiezoType::count:
                break;
        }
        return kPiezoGain[2] * adj.lp.process (adj.eq2.process (adj.eq1.process (adj.hp.process (in.bridgeForce))));
    }

    float fingerboard (const PickupInputs& in) noexcept
    {
        const float c = fbContactHp.process (in.contact);
        // The contact transient peaks 20+ dB above its RMS: limit it smoothly, as the
        // pickup's preamp would (same ceiling as the microphone's click path).
        const float click = kFbClickCeiling * std::tanh (kFbContactGain * (c + 0.7f * fbVoice.process (c)) / kFbClickCeiling);
        const float neck = kFbNeckGain * fbNeckLp.process (fbNeckPeak.process (fbNeckHp.process (in.bridgeForce)));
        // The whole stem is peaky (transients 20+ dB over its RMS): its preamp limits it softly.
        const float y = click + neck + kFbClackGain * in.clack;
        return kFbStemCeiling * std::tanh (y / kFbStemCeiling);
    }

    Voice foot, wing, adj;
    Biquad magHp, magRes, fbContactHp, fbVoice, fbNeckHp, fbNeckPeak, fbNeckLp;
    PickupLevels lv;
    Wanted want;
};
} // namespace ssn

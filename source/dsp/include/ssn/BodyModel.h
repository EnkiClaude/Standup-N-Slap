// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"

#include <array>

namespace ssn
{
/** Modal body and radiation: what a microphone in front of the bridge hears (Phase 4,
    docs/design/body-pickups.md).

    Bridge force → { low body modes (A0 air, CBR, B1−, B1+, T1, C3 and three fitted modes)
                    + bridge hill + 32 dense high-frequency modes (radiation-weighted, alternating
                    sign) } → radiation high-pass (missing fundamental) → floor / end-pin shelf.

    The gains were fitted so a pizz rendered through the engine matches the 1/3-octave LTAS
    of the corpus pizz notes (research/prototypes/body_fit.py, ltas_fit.py). A second input
    carries the fingerboard contact force radiated by the neck, which dominates the slap
    click (docs/design/string-core.md §8). */
class BodyModel
{
public:
    void prepare (double fs) noexcept;
    void reset() noexcept;

    struct Output { float body, neck; };
    /** Body (bridge path) and neck (click path) contributions, kept apart so the click can
        be limited on its own. */
    Output process (float bridgeDrive, float contactForce) noexcept;

    /** Pre-charges the filters for a step of `delta` in the (quasi-static) bridge drive. */
    void primeDelta (float delta) noexcept;

    void setNeckLevel (float linear) noexcept { neckLevel = linear; }
    void snapLevels() noexcept { neckCur = neckLevel; } ///< no glide (nothing is sounding)
    /** Floor coupling through the end pin: a low shelf at 120 Hz, dB (0 = as fitted). */
    void setFloorDb (float db) noexcept;

    /** Body construction: 0 = carved (as fitted to the corpus), 0.5 = hybrid (carved top,
        laminated back and ribs), 1 = laminated plywood. [est] No measured comparison was
        found (docs/design/body-pickups.md §Body variants).
        - Laminated plates are stiffer (plate modes +6 %, corpus modes +4 %) and more damped by
          the glue layers (Q × 0.65 / × 0.8).
        - Plate modes: a mode's peak mobility scales with Q, so the gain follows the Q.
        - Corpus modes keep their strength (the laminated back and ribs are stiff).
        - Above 2 kHz the laminate loses a further 2 dB (less "complexity"), and the bridge
          hill is 25 % weaker.
        - The air mode A0 is unchanged.
        The result: quieter, relatively bassier and shorter-ringing, as players describe
        plywood basses. */
    void setConstruction (float construction) noexcept;
    float getConstruction() const noexcept { return construction; }

    /** Neck path calibration: with the engine's click ceiling, a slap pull at velocity 0.8
        gives a click (> 2 kHz, 30 ms) of −8 … −11 dB re note peak (target −6 … −15). */
    static constexpr float kNeckGain = 2.5f;

    struct Mode { float f, q, gain; };
    static constexpr int kNumLowModes = 9;
    static constexpr int kNumTailModes = 32;
    static constexpr float kRadiationHighPassHz = 73.0f;
    static constexpr float kBridgeHillHz = 480.0f, kBridgeHillQ = 1.2f, kBridgeHillGain = 0.195f;

private:
    // [est] frequencies inside the published ranges (Askenfelt 1982; Brown 2004; RESEARCH.md §3),
    // gains fitted to the corpus LTAS (A0 = 1).
    static constexpr std::array<Mode, kNumLowModes> kLowModes { {
        { 66.0f, 12.0f, 1.4f },     // A0  Helmholtz air mode
        { 82.0f, 16.0f, 0.1525f },  // CBR corpus bending
        { 101.0f, 20.0f, 0.95f },   // B1−
        { 117.0f, 22.0f, 0.642f },  // B1+
        { 150.0f, 22.0f, 0.393f },  // T1  top
        { 196.0f, 18.0f, 0.408f },  // C3
        { 252.0f, 16.0f, 0.336f },  // fitted
        { 318.0f, 15.0f, 0.318f },  // fitted
        { 395.0f, 14.0f, 0.008f },  // fitted
    } };
    /** Dense modes 0.42–6.8 kHz: log-spaced, ±3 % fixed jitter, alternating sign; the gain
        rises with frequency (plate radiation efficiency below coincidence) then rolls off. */
    static constexpr std::array<Mode, kNumTailModes> kTailModes { {
        { 419.2f, 9.00f, +0.07500f },  { 484.5f, 9.23f, -0.11095f },  { 500.3f, 9.45f, +0.11106f },
        { 564.2f, 9.68f, -0.13903f },  { 621.3f, 9.90f, +0.11500f },  { 681.0f, 10.13f, -0.14000f },
        { 751.5f, 10.35f, +0.23748f }, { 785.8f, 10.58f, -0.25813f }, { 886.6f, 10.81f, +0.29000f },
        { 960.4f, 11.03f, -0.37557f }, { 1060.6f, 11.26f, +0.32000f }, { 1163.9f, 11.48f, -0.30000f },
        { 1268.6f, 11.71f, +0.26000f }, { 1354.8f, 11.94f, -0.36618f }, { 1483.2f, 12.16f, +0.35534f },
        { 1643.0f, 12.39f, -0.34348f }, { 1771.4f, 12.61f, +0.33501f }, { 1949.2f, 12.84f, -0.32455f },
        { 2160.6f, 13.06f, +0.39816f }, { 2370.3f, 13.29f, -0.40000f }, { 2610.6f, 13.52f, +0.44000f },
        { 2835.6f, 13.74f, -0.84235f }, { 3182.5f, 13.97f, +1.15787f }, { 3372.2f, 14.19f, -1.35823f },
        { 3617.7f, 14.42f, +1.64853f }, { 4109.6f, 14.65f, -2.10291f }, { 4542.4f, 14.87f, +1.85765f },
        { 4965.5f, 15.10f, -1.66363f }, { 5204.2f, 15.32f, +1.56964f }, { 5756.2f, 15.55f, -1.38537f },
        { 6308.2f, 15.77f, +1.23684f }, { 6839.4f, 16.00f, -1.11897f },
    } };
    /** Fingerboard/neck plate resonances [est]: spread each ~0.1 ms impact over a few ms. */
    static constexpr std::array<Mode, 4> kNeckModes { { { 1400.0f, 6.0f, 0.3f }, { 2700.0f, 7.0f, 0.8f },
                                                       { 4800.0f, 7.0f, 1.0f }, { 8500.0f, 6.0f, 1.2f } } };

    /** Bridge hill + low modes + tail modes, gains folded in (one vectorised bank). */
    BiquadBank<1 + kNumLowModes + kNumTailModes> modes;
    BiquadBank<4> neckModes;
    Biquad hp1, hp2, floorShelf, neckHp1, neckHp2;
    void designModes() noexcept;

    double sampleRate = 48000.0;
    float neckLevel = 1.0f, neckCur = 1.0f, neckCoef = 1.0f, floorDb = 0.0f, construction = 0.0f;
};
} // namespace ssn

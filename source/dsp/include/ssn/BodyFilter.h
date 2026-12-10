// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Biquad.h"

#include <array>

namespace ssn
{
/** Interim "mic in front of the bridge" body model (Phase 2; replaced by the modal body and
    radiation model of Phase 4). Same structure as research/prototypes/common.py mic_model:
    bridge force → 8 body resonances + bridge hump + direct path, then the steep radiation
    loss below A0 (missing fundamental). A second input carries the fingerboard contact force
    radiated by the neck, which dominates the snap click (docs/design/string-core.md §4). */
class BodyFilter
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

    /** Neck path calibration: with the engine's click ceiling, a slap pull at velocity 0.8
        gives a click (> 2 kHz, 30 ms) of −8 … −11 dB re note peak (target −6 … −15). */
    static constexpr float kNeckGain = 2.5f;

private:
    struct Mode { float f, q, gain; };
    static constexpr std::array<Mode, 8> kModes { { { 64.0f, 14.0f, 1.0f }, { 101.0f, 20.0f, 0.8f },
                                                   { 114.0f, 24.0f, 0.9f }, { 155.0f, 24.0f, 0.6f },
                                                   { 208.0f, 18.0f, 0.45f }, { 265.0f, 16.0f, 0.35f },
                                                   { 340.0f, 14.0f, 0.3f }, { 430.0f, 12.0f, 0.25f } } };
    std::array<Biquad, 8> modes;
    /** Fingerboard/neck plate resonances [est]: spread each ~0.1 ms impact over a few ms. */
    static constexpr std::array<Mode, 4> kNeckModes { { { 1400.0f, 6.0f, 0.3f }, { 2700.0f, 7.0f, 0.8f },
                                                       { 4800.0f, 7.0f, 1.0f }, { 8500.0f, 6.0f, 1.2f } } };
    std::array<Biquad, 4> neckModes;
    Biquad hump, direct, hp1, hp2, neckHp1, neckHp2;
    float neckLevel = 1.0f;
};
} // namespace ssn

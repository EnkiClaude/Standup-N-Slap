// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Parameters.h"

#include <span>
#include <string_view>

/** Factory presets (Phase 6). Each preset is a list of parameter overrides on top of the
    defaults; any parameter it does not name is reset to its default when it loads.

    Every preset is covered by a golden-render test (tests/test_Presets.cpp) that plays its
    phrase and compares level and spectrum with tests/golden/presets.txt. */
namespace ssn::presets
{
struct Setting
{
    std::string_view id;
    float value; ///< plain value; choices and toggles by index
};

/** The test phrase that shows the preset off. */
enum class Phrase { walking, slap, ballad, arco, lowArco, lowWalking };

struct Preset
{
    std::string_view name;
    std::string_view description;
    Phrase phrase;
    std::span<const Setting> settings;
};

std::span<const Preset> factory() noexcept;

/** The defaults with the preset's overrides applied (unknown IDs are ignored, values are sanitised). */
params::Values values (const Preset& p) noexcept;
} // namespace ssn::presets

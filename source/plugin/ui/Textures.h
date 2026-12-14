// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Procedural surface textures (no bitmaps in the repository): wood grain, brushed metal and
    a fine leather grain, from seeded value noise. They are generated once at twice the design
    size, so they stay sharp when the editor is scaled up. */
namespace ssnui::textures
{
/** Wood with its grain running vertically (along the instrument) or horizontally. */
juce::Image wood (int width, int height, juce::Colour light, juce::Colour dark, float linesPerPixel,
                  bool vertical, juce::uint32 seed, float waviness = 1.0f);
/** Dark brushed metal (horizontal streaks). */
juce::Image brushedMetal (int width, int height, juce::Colour base, juce::uint32 seed);
/** A fine, low-contrast leather / Tolex grain. */
juce::Image leather (int width, int height, juce::Colour base, juce::uint32 seed);

/** Shared textures at 2 × the editor's design size, made on first use (message thread). */
struct Shared
{
    Shared();
    juce::Image background, panel, header;
};
} // namespace ssnui::textures

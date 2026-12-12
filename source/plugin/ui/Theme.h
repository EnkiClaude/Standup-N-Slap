// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Colours, sizes and the vector look-and-feel of the editor (Phase 6). Everything is drawn
    with paths at the editor's design size and scaled as a whole, so it stays sharp at any size. */
namespace ssnui
{
namespace colours
{
    const juce::Colour background { 0xff1e140e };  // dark walnut
    const juce::Colour panel      { 0xff2a1c14 };
    const juce::Colour panelEdge  { 0xff4a3426 };
    const juce::Colour text       { 0xffeadcc2 };  // ivory
    const juce::Colour textDim    { 0xff9c8a70 };
    const juce::Colour accent     { 0xffd9a441 };  // amber varnish
    const juce::Colour accentDim  { 0xff6b5222 };
    const juce::Colour track      { 0xff3c2b20 };
    const juce::Colour wood       { 0xff8a4b22 };  // body top
    const juce::Colour woodDark   { 0xff4e2812 };
    const juce::Colour ebony      { 0xff15100c };  // fingerboard
    const juce::Colour steel      { 0xffcfd3d6 };
    const juce::Colour gut        { 0xffe6d3a3 };
    const juce::Colour synthetic  { 0xff9b8f9f };
}

constexpr int kDesignWidth = 1000, kDesignHeight = 620;
constexpr int kHeaderHeight = 54;

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& background,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (13.0f); }
    juce::Font getPopupMenuFont() override { return juce::FontOptions (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return juce::FontOptions (14.0f, juce::Font::bold); }
};
} // namespace ssnui
